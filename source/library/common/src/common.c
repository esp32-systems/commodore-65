// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common.c
//      Purpose :   Common code
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdarg.h>
#include "common_module.h"
#include "common_module_local.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "driver/i2c_master.h"

static COMUPDATEFUNCTION updateFunctions[MAX_UPDATE_FUNCS];                         // Update functions
static uint32_t updateFunctionCount = 0;
static i2c_master_bus_handle_t i2cBus = NULL;                                       // Created when first wanted.

/**
 * @brief      The ESP-IDF entry point : runs the application, in the main task (core 0).
 */
void app_main(void) {
    COMInitialise();
    MAINPROGRAM();
}

/**
 * @brief      Common initialise code.
 */
void COMInitialise(void) {
    static bool isInitialised = false;                                              // Only initialise once.
    if (isInitialised) return;
    isInitialised = true;
    updateFunctionCount = 0;                                                        // No defined update functions
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    usb_serial_jtag_driver_install(&config);                                        // Buffered USB Serial/JTAG, so that
    usb_serial_jtag_vfs_use_driver();                                               // bytes can be read without waiting.
}

/**
 * @brief      This allows the runtime version to stop, when false it will exit.
 *             On the board, this is an infinite loop
 *
 * @return     true if running.
 */
bool COMAppRunning(void) {
    return true;                                                                    // So we are always running.
}

/**
 * @brief      Send a byte over the serial link : the USB-C port the log uses, as it is,
 *             with no CR added.
 *
 * @param[in]  byte  The byte.
 */
void COMSerialWrite(uint8_t byte) {
    fflush(stdout);                                                                 // After anything logged before it.
    usb_serial_jtag_write_bytes(&byte,1,0);
}

/**
 * @return     The next byte received on the serial link, or -1 if none has been.
 */
int COMSerialRead(void) {
    uint8_t byte;
    return (usb_serial_jtag_read_bytes(&byte,1,0) == 1) ? byte : -1;
}

/**
 * @brief      Print string on debug log.
 *
 * @param      format     Format string
 * @param[in]  <unnamed>  Data for format string.
 */
void COMPrint(char *format,...) {
    char buf[128];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, 128, format, args);
    COMWrite(buf);COMWrite("\n");
    va_end(args);
}

/**
 * @brief      Write a string to the log.
 *
 * @param      s     string to write.
 */
void COMWrite(char *s) {
    printf("%s",s);
    fflush(stdout);
}

/**
 * @brief      Report an error
 *
 * @param      msg       Error message
 * @param[in]  line      Line number
 * @param      fileName  Source file
 */
void COMError(char *msg,int line,char *fileName) {
    COMPrint("[ERROR] %s (%s:%d)",msg,fileName,line);
}

/**
 * @brief      Return the system clock
 *
 * @return     Elapsed time in milliseconds
 */
uint32_t COMClock(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

/**
 * @brief      Get elapsed time since start, in microseconds
 *
 * @return     time in 1MHz ticks
 */
uint64_t COMClockMicroseconds(void) {
    return (uint64_t)esp_timer_get_time();
}

/**
 * @brief      Delay for a given time period, updating in the background.
 *
 * @param[in]  ms    The milliseconds
 */
void COMWait(uint32_t ms) {
    uint32_t endTime = COMClock() + ms;
    while (COMClock() < endTime && COMAppRunning()) {
        COMUpdate();
    }
}

/**
 * @brief      Register an update function
 *
 * @param[in]  updateFunc  Update function to register
 */
void COMAddUpdateFunction(COMUPDATEFUNCTION updateFunc) {
    if (updateFunctionCount < MAX_UPDATE_FUNCS) {
        updateFunctions[updateFunctionCount++] = updateFunc;
    }
}

/**
 * @brief      Update all registered updateable modules.
 */
void COMUpdate(void) {
    for (int i = 0;i < updateFunctionCount;i++) {
        (*updateFunctions[i])();
    }
}

/**
 * @brief      Get an approximation of the amount of free system memory.
 *
 * @return     Free internal (on chip) memory in bytes.
 */
uint32_t COMGetFreeSystemMemory(void) {
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
}

/**
 * @brief      Get Platform Name
 *
 * @return     Platform Name
 */
char *COMPlatformName(void) {
    return "ESP32-P4";
}

/**
 * @brief      Get the board's I2C bus, creating it the first time.
 *
 * @return     The bus, an i2c_master_bus_handle_t.
 */
void *COMGetI2CBus(void) {
    if (i2cBus == NULL) {
        i2c_master_bus_config_t config = {
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .i2c_port = I2C_PORT,
            .sda_io_num = I2C_SDA_GPIO,
            .scl_io_num = I2C_SCL_GPIO,
            .flags.enable_internal_pullup = true,
        };
        if (i2c_new_master_bus(&config,&i2cBus) != ESP_OK) ERROR("I2C bus");
    }
    return i2cBus;
}
