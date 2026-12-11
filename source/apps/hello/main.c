// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Board bring up : logs the chip, the memory and a count once a second.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "c65pc.h"
#ifndef RUNTIME
#include "esp_chip_info.h"
#include "esp_heap_caps.h"
#endif

/**
 * @brief      Log the chip and memory, then a count, once a second, for ever.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    #ifndef RUNTIME
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    LOG("%s revision %d.%d, %d cores",COMPlatformName(),chip.revision / 100,chip.revision % 100,chip.cores);
    LOG("PSRAM %u bytes, internal free %u bytes",
            (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM),(unsigned)COMGetFreeSystemMemory());
    #else
    LOG("%s, free %u bytes",COMPlatformName(),(unsigned)COMGetFreeSystemMemory());
    #endif
    int count = 0;
    while (COMAppRunning()) {
        LOG("Tick %d",count++);
        COMWait(1000);
    }
    return 0;
}
