// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Storage test : lists the root directory of the SD card (or USB key), then
//                  writes a file, reads it back, checks it and deletes it.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "c65pc.h"

#define TEST_FILE   "c65test.dat"
#define TEST_SIZE   (100000)

static uint8_t *buffer;                                                             // TEST_SIZE bytes, from the heap.

/**
 * @brief      List the root directory.
 */
static void ListRoot(void) {
    int32_t handle = FSOpenDirectory("/");
    if (handle < 0) { LOG("Open directory failed %d",(int)handle);return; }
    FSOBJECTINFO info;
    int count = 0;
    while (FSReadDirectory(handle,&info) == 0) {
        LOG("  %-32s %s %u",info.name,info.isDirectory ? "<DIR>" : "     ",(unsigned)info.size);
        count++;
    }
    FSCloseDirectory(handle);
    LOG("%d entries",count);
}

/**
 * @brief      Write, read back and check a file.
 *
 * @return     true if it worked.
 */
static bool ReadWriteTest(void) {
    for (int i = 0;i < TEST_SIZE;i++) buffer[i] = (uint8_t)(i * 7 + (i >> 8));
    if (FSCreate(TEST_FILE) != 0) { LOG("Create failed");return false; }
    int32_t handle = FSOpen(TEST_FILE);
    if (handle < 0) { LOG("Open failed %d",(int)handle);return false; }
    uint32_t start = COMClock();
    int32_t written = FSWrite(handle,buffer,TEST_SIZE);
    FSClose(handle);
    uint32_t writeTime = COMClock() - start;
    if (written != TEST_SIZE) { LOG("Write failed %d",(int)written);return false; }

    memset(buffer,0,TEST_SIZE);
    handle = FSOpen(TEST_FILE);
    start = COMClock();
    int32_t read = FSRead(handle,buffer,TEST_SIZE);
    FSClose(handle);
    uint32_t readTime = COMClock() - start;
    if (read != TEST_SIZE) { LOG("Read failed %d",(int)read);return false; }
    for (int i = 0;i < TEST_SIZE;i++) {
        if (buffer[i] != (uint8_t)(i * 7 + (i >> 8))) { LOG("Data wrong at %d",i);return false; }
    }
    LOG("%d bytes : written in %ums, read in %ums",TEST_SIZE,(unsigned)writeTime,(unsigned)readTime);
    return FSDelete(TEST_FILE) == 0;
}

/**
 * @brief      Run the test once, then wait.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    buffer = malloc(TEST_SIZE);
    STGInitialise();
    if (STGIsAvailable()) {
        ListRoot();
        LOG("Read/write test %s",ReadWriteTest() ? "passed" : "FAILED");
    }
    while (COMAppRunning()) COMWait(1000);
    return 0;
}
