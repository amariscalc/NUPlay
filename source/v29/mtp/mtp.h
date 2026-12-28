// SPDX-License-Identifier: MIT
// MTP responder: parses commands from the host and answers them.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MTP_CHUNK (1u << 20)   // largest dataset (object info, handle lists, ...)
#define MTP_XFER  (8u << 20)   // USB transfer size for file data (1 MiB: ~76 MiB/s up, 8 MiB: ~103)

bool mtpInit(void);
void mtpExit(void);
/// Forget the session after the host went away.
void mtpReset(void);
/// Show the games' saves (saves.h, scanned by the caller) instead of the SD
/// card, or back. Forgets every handle: restart USB so the client re-reads.
void mtpSetSavesMode(bool on);
/// Buffer for the next command container (page-aligned, 0x1000 bytes).
uint8_t* mtpCommandBuffer(void);
/// The file being copied, or the last one. Any thread may ask.
typedef struct {
    char name[128];
    uint64_t done, total;   // bytes; total is 0 when the host did not say
    double speed;           // bytes per second since the copy began
    unsigned received;      // files stored on the SD card since mtpInit
    bool active, failed;
    bool toDevice;          // from the computer to the SD card
    char refused[128];      // the last file, when the SD card has no room for it ("": it had)
    uint64_t refusedSize, refusedFree;   // its bytes (0 when the host did not say), and the free ones
} MtpProgress;
void mtpGetProgress(MtpProgress* out);
/// Handle one container received on bulk OUT. Returns false on a transport
/// error, after which USB should be reset.
bool mtpHandle(const uint8_t* data, uint32_t len);
