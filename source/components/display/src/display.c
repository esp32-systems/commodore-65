// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display.c
//      Purpose :   The HDMI display : MIPI DSI to the LT8912B bridge, 1280 x 720 60Hz.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The DSI's DPI controller reads the frame buffer, in PSRAM, by DMA, continually. The
//      CPU writes it through the cache, so lines written must be flushed (DSPFlush) before
//      the DMA sees them.
//
//      Writing PSRAM through the cache is slow, so rows built by the emulator (DSPRowBuffer,
//      DSPRowOutput), in internal RAM, are copied to it by DMA, which doesn't use the CPU.
//      Anything drawing straight to the frame buffer gets it from DSPGetFrameBuffer(), which
//      first waits for the rows queued to be done.
//
// *******************************************************************************************
// *******************************************************************************************

#ifndef RUNTIME                                                                     // The runtime has its own (render.c).

#include <string.h>
#include "display_module.h"
#include "display_module_local.h"
#include "esp_lcd_lt8912b.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_ldo_regulator.h"
#include "esp_cache.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_private/gdma.h"
#include "esp_private/gdma_link.h"

static uint8_t *frameBuffer = NULL;

#define ROW_BUFFERS         (6)                                                     // Rows that can be waiting
#define ROW_LINES           (3)                                                     // Up to 3 display lines each

//
//      The rows are copied by a GDMA channel pair, memory to memory. Each buffer has its own
//      lists for it, made once : the source is the same line once for each line it goes to, so
//      it is built, and written back from the cache, only once. (esp_async_memcpy() can't do
//      that, and makes and frees its lists for every copy.) They are started one at a time, in
//      order : readyRows is a ring of the buffers to do, from readyTail to readyHead.
//
static uint8_t *rowMemory;                                                          // ROW_BUFFERS rows of DSP_STRIDE
static gdma_link_list_handle_t rowFrom[ROW_BUFFERS],rowTo[ROW_BUFFERS];             // Their lists
static gdma_channel_handle_t copyFrom,copyTo;                                       // The channels (TX and RX)
static portMUX_TYPE rowLock = portMUX_INITIALIZER_UNLOCKED;                         // For these :
static int readyRows[ROW_BUFFERS];
static uint32_t readyHead = 0,readyTail = 0;                                        // (Counts, ever.)
static bool copying = false;                                                        // The one at readyTail is being done

static QueueHandle_t freeRows = NULL;                                               // Buffers free.
static volatile int rowsWaiting = 0;                                                // Given out, and not yet copied.
static volatile bool cacheStale = false;                                            // The DMA has written since the
                                                                                    // cache was last invalidated.
static void IRAM_ATTR _CopyNext(void) {                                             // Start the next, if there is one and
    if (copying || readyTail == readyHead) return;                                  // none is being done (with rowLock).
    copying = true;
    int n = readyRows[readyTail % ROW_BUFFERS];
    gdma_start(copyTo,gdma_link_get_head_addr(rowTo[n]));
    gdma_start(copyFrom,gdma_link_get_head_addr(rowFrom[n]));
}

static bool IRAM_ATTR _RowCopied(gdma_channel_handle_t channel,gdma_event_data_t *event,void *user) {
    BaseType_t woken = pdFALSE;
    portENTER_CRITICAL_ISR(&rowLock);
    uint8_t *row = rowMemory + readyRows[readyTail % ROW_BUFFERS] * DSP_STRIDE;
    readyTail++;
    copying = false;
    _CopyNext();
    portEXIT_CRITICAL_ISR(&rowLock);
    xQueueSendFromISR(freeRows,&row,&woken);
    __atomic_sub_fetch(&rowsWaiting,1,__ATOMIC_SEQ_CST);
    return woken == pdTRUE;
}

static void _StartRowCopier(void) {
    gdma_channel_alloc_config_t from = { .direction = GDMA_CHANNEL_DIRECTION_TX,.flags.reserve_sibling = 1 };
    if (gdma_new_axi_channel(&from,&copyFrom) != ESP_OK) ERROR("Display DMA");
    gdma_channel_alloc_config_t to = { .direction = GDMA_CHANNEL_DIRECTION_RX,.sibling_chan = copyFrom };
    if (gdma_new_axi_channel(&to,&copyTo) != ESP_OK) ERROR("Display DMA");

    uint32_t freeTriggers = 0;                                                      // Joined, memory to memory.
    gdma_get_free_m2m_trig_id_mask(copyFrom,&freeTriggers);
    if (freeTriggers == 0) ERROR("Display DMA");
    gdma_trigger_t trigger = GDMA_MAKE_TRIGGER(GDMA_TRIG_PERIPH_M2M,0);
    trigger.instance_id = __builtin_ctz(freeTriggers);
    if (gdma_connect(copyTo,trigger) != ESP_OK || gdma_connect(copyFrom,trigger) != ESP_OK) ERROR("Display DMA");

    gdma_strategy_config_t strategy = { .owner_check = false,.auto_update_desc = false,.eof_till_data_popped = true };
    gdma_transfer_config_t transfer = { .max_data_burst_size = 64,.access_ext_mem = true };
    gdma_rx_event_callbacks_t callbacks = { .on_recv_eof = _RowCopied };
    if (gdma_apply_strategy(copyFrom,&strategy) != ESP_OK || gdma_apply_strategy(copyTo,&strategy) != ESP_OK ||
        gdma_config_transfer(copyFrom,&transfer) != ESP_OK || gdma_config_transfer(copyTo,&transfer) != ESP_OK ||
        gdma_register_rx_event_callbacks(copyTo,&callbacks,NULL) != ESP_OK) ERROR("Display DMA");

    freeRows = xQueueCreate(ROW_BUFFERS,sizeof(uint8_t *));
    rowMemory = heap_caps_aligned_alloc(64,ROW_BUFFERS * DSP_STRIDE,MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    if (freeRows == NULL || rowMemory == NULL) ERROR("Display rows");
    gdma_link_list_config_t list = { .num_items = ROW_LINES,.item_alignment = 8 };  // (8 : the AXI DMA's.)
    for (int i = 0;i < ROW_BUFFERS;i++) {
        if (gdma_new_link_list(&list,&rowFrom[i]) != ESP_OK || gdma_new_link_list(&list,&rowTo[i]) != ESP_OK) ERROR("Display rows");
        uint8_t *row = rowMemory + i * DSP_STRIDE;
        xQueueSend(freeRows,&row,0);
    }
}

static void (*waitForRows)(void) = NULL;

/**
 * @brief      Set what DSPGetFrameBuffer() calls first : it should wait until any rows still
 *             to be output (by another task) have been.
 */
void DSPSetWait(void (*wait)(void)) {
    waitForRows = wait;
}

/**
 * @return     A row to build (DSP_STRIDE bytes, internal RAM), for DSPRowOutput() : waits
 *             for one to be free.
 */
uint8_t *DSPRowBuffer(void) {
    uint8_t *row;
    xQueueReceive(freeRows,&row,portMAX_DELAY);
    __atomic_add_fetch(&rowsWaiting,1,__ATOMIC_SEQ_CST);
    return row;
}

/**
 * @brief      Copy a row built (from DSPRowBuffer()) to the frame buffer, by DMA, which
 *             doesn't use the CPU or the cache. Whole lines are copied (they are then
 *             one block), so the row outside x..x+width is made black. The row is given
 *             back when the copy is done.
 *
 * @param      row    The row
 * @param[in]  x      The first byte (of DSP_STRIDE) of the picture
 * @param[in]  width  How many bytes
 * @param[in]  y      The first line it goes to
 * @param[in]  rows   How many lines (each the same, up to 3)
 */
void DSPRowOutput(uint8_t *row,int x,int width,int y,int rows) {
    if (x > 0) memset(row,0,x);
    if (x + width < DSP_STRIDE) memset(row + x + width,0,DSP_STRIDE - x - width);
    cacheStale = true;
    esp_cache_msync(row,DSP_STRIDE,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    int n = (row - rowMemory) / DSP_STRIDE;
    gdma_buffer_mount_config_t from[ROW_LINES] = { 0 },to[ROW_LINES] = { 0 };       // The same line, to each of its lines
    for (int r = 0;r < rows;r++) {
        from[r].buffer = row;
        to[r].buffer = frameBuffer + (y + r) * DSP_STRIDE;
        from[r].length = to[r].length = DSP_STRIDE;
        from[r].buffer_alignment = to[r].buffer_alignment = 64;
    }
    from[rows-1].flags.mark_eof = 1;
    from[rows-1].flags.mark_final = to[rows-1].flags.mark_final = GDMA_FINAL_LINK_TO_NULL;
    if (gdma_link_mount_buffers(rowFrom[n],0,from,rows,NULL) != ESP_OK ||
        gdma_link_mount_buffers(rowTo[n],0,to,rows,NULL) != ESP_OK) ERROR("Display row");
    portENTER_CRITICAL(&rowLock);
    readyRows[readyHead++ % ROW_BUFFERS] = n;
    _CopyNext();
    portEXIT_CRITICAL(&rowLock);
}

/**
 * @brief      Create an LT8912B register interface on the board's I2C bus.
 *
 * @param[in]  address  I2C address (the bridge has three : main, CEC/DSI, AVI)
 *
 * @return     The interface.
 */
static esp_lcd_panel_io_handle_t CreateIO(int address) {
    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_i2c_config_t config = LT8912B_IO_CFG(LT8912B_I2C_HZ,address);
    if (esp_lcd_new_panel_io_i2c((i2c_master_bus_handle_t)COMGetI2CBus(),&config,&io) != ESP_OK) ERROR("LT8912B I2C");
    return io;
}

/**
 * @brief      Start the display : power the DSI PHY, set up the bus and the bridge, and
 *             clear the frame buffer.
 */
void DSPInitialise(void) {
    static bool isInitialised = false;                                              // Only initialise once.
    if (isInitialised) return;
    isInitialised = true;

    esp_ldo_channel_handle_t ldo = NULL;                                            // Power the DSI PHY.
    esp_ldo_channel_config_t ldoConfig = { .chan_id = DSI_PHY_LDO_CHANNEL,.voltage_mv = DSI_PHY_LDO_MV };
    if (esp_ldo_acquire_channel(&ldoConfig,&ldo) != ESP_OK) ERROR("DSI LDO");

    esp_lcd_dsi_bus_handle_t dsiBus = NULL;                                         // The DSI bus (and its PHY).
    esp_lcd_dsi_bus_config_t busConfig = {
        .bus_id = 0,
        .num_data_lanes = DSI_LANES,
        .phy_clk_src = 0,                                                           // Default.
        .lane_bit_rate_mbps = DSI_LANE_MBPS,
    };
    if (esp_lcd_new_dsi_bus(&busConfig,&dsiBus) != ESP_OK) ERROR("DSI bus");

    esp_lcd_panel_lt8912b_io_t io = {                                               // The bridge's registers.
        .main = CreateIO(LT8912B_IO_I2C_MAIN_ADDRESS),
        .cec_dsi = CreateIO(LT8912B_IO_I2C_CEC_ADDRESS),
        .avi = CreateIO(LT8912B_IO_I2C_AVI_ADDRESS),
    };

    esp_lcd_dpi_panel_config_t dpiConfig = LT8912B_1280x720_PANEL_60HZ_DPI_CONFIG_WITH_FBS(1);
    lt8912b_vendor_config_t vendorConfig = {
        .mipi_config = { .dsi_bus = dsiBus,.dpi_config = &dpiConfig,.lane_num = DSI_LANES },
        .video_timing = ESP_LCD_LT8912B_VIDEO_TIMING_1280x720_60Hz(),
    };
    esp_lcd_panel_dev_config_t panelConfig = {
        .bits_per_pixel = 24,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .reset_gpio_num = -1,
        .vendor_config = &vendorConfig,
    };
    esp_lcd_panel_handle_t panel = NULL;
    if (esp_lcd_new_panel_lt8912b(&io,&panelConfig,&panel) != ESP_OK) ERROR("LT8912B panel");
    if (esp_lcd_panel_reset(panel) != ESP_OK) ERROR("LT8912B reset");
    if (esp_lcd_panel_init(panel) != ESP_OK) ERROR("LT8912B init");

    void *fb = NULL;
    if (esp_lcd_dpi_panel_get_frame_buffer(panel,1,&fb) != ESP_OK) ERROR("Frame buffer");
    frameBuffer = (uint8_t *)fb;
    memset(frameBuffer,0,DSP_STRIDE * DSP_HEIGHT);
    DSPFlush(0,DSP_HEIGHT);
    _StartRowCopier();
}

/**
 * @return     The frame buffer : DSP_HEIGHT lines of DSP_STRIDE bytes, 3 bytes a pixel
 *             (blue, green, red).
 */
uint8_t *DSPGetFrameBuffer(void) {
    if (waitForRows != NULL) waitForRows();                                         // Those not given to the DMA yet.
    while (__atomic_load_n(&rowsWaiting,__ATOMIC_SEQ_CST) != 0) vTaskDelay(1);        // Rows first : they would draw over.
    if (cacheStale) {                                                               // The DMA wrote : what the cache has
        cacheStale = false;                                                         // of it is old.
        esp_cache_msync(frameBuffer,DSP_STRIDE * DSP_HEIGHT,ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    }
    return frameBuffer;
}

/**
 * @brief      Write lines from the cache to the frame buffer, so that they are shown.
 *
 * @param[in]  y      First line
 * @param[in]  lines  Number of lines
 */
void DSPFlush(int y,int lines) {
    if (y < 0) { lines += y;y = 0; }
    if (y + lines > DSP_HEIGHT) lines = DSP_HEIGHT - y;
    if (lines <= 0 || frameBuffer == NULL) return;
    esp_cache_msync(frameBuffer + y * DSP_STRIDE,lines * DSP_STRIDE,
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
}

#endif
