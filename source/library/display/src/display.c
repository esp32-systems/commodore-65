// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display.c
//      Purpose :   The HDMI display : MIPI DSI to the LT8912B bridge, 1280 x 720 60Hz.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The DSI's DPI controller reads the frame buffer, in PSRAM, by DMA, continually. The
//      CPU writes it through the cache, so lines written must be flushed (DSPFlush) before
//      the DMA sees them.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "display_module.h"
#include "display_module_local.h"
#include "esp_lcd_lt8912b.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_ldo_regulator.h"
#include "esp_cache.h"
#include "driver/i2c_master.h"

static uint8_t *frameBuffer = NULL;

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
}

/**
 * @return     The frame buffer : DSP_HEIGHT lines of DSP_STRIDE bytes, 3 bytes a pixel
 *             (blue, green, red).
 */
uint8_t *DSPGetFrameBuffer(void) {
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

/**
 * @brief      Write one pixel. It is not flushed.
 *
 * @param[in]  x     Horizontal, 0 to DSP_WIDTH-1
 * @param[in]  y     Vertical, 0 to DSP_HEIGHT-1
 * @param[in]  rgb   Colour, $RRGGBB
 */
void DSPSetPixel(int x,int y,uint32_t rgb) {
    if (x < 0 || y < 0 || x >= DSP_WIDTH || y >= DSP_HEIGHT) return;
    uint8_t *p = frameBuffer + y * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL;
    p[0] = rgb & 0xFF;p[1] = (rgb >> 8) & 0xFF;p[2] = (rgb >> 16) & 0xFF;
}

/**
 * @brief      Fill a rectangle, clipped to the display. It is not flushed.
 *
 * @param[in]  x     Left
 * @param[in]  y     Top
 * @param[in]  w     Width
 * @param[in]  h     Height
 * @param[in]  rgb   Colour, $RRGGBB
 */
void DSPFillRect(int x,int y,int w,int h,uint32_t rgb) {
    if (x < 0) { w += x;x = 0; }
    if (y < 0) { h += y;y = 0; }
    if (x + w > DSP_WIDTH) w = DSP_WIDTH - x;
    if (y + h > DSP_HEIGHT) h = DSP_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    for (int i = 0;i < w;i++) DSPSetPixel(x + i,y,rgb);                             // One line,
    for (int j = 1;j < h;j++) {                                                     // copied down.
        memcpy(frameBuffer + (y + j) * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL,
               frameBuffer + y * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL,w * DSP_BYTES_PER_PIXEL);
    }
}
