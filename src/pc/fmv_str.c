// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fmv_str.h"
#include <string.h>

enum {
    RAW_BYTES = 2352,
    MODE2_BYTES = 2336,
    SYNC_AND_ADDRESS = RAW_BYTES - MODE2_BYTES,
    XA_SUBHEADER_BYTES = 8,
    STR_HEADER_BYTES = 32,
    XA_AUDIO = 0x04,
    XA_REALTIME = 0x40,
};

static const uint8_t mode2Header[SYNC_AND_ADDRESS] = {
    0,    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0,    0,    0,    0,    2,
};

static unsigned Read16(const uint8_t* p) { return p[0] | (p[1] << 8); }

static uint32_t Read32(const uint8_t* p) {
    return Read16(p) | ((uint32_t)Read16(p + 2) << 16);
}

bool FmvStr_Open(FmvStr* str, const char* path) {
    uint8_t header[SYNC_AND_ADDRESS + XA_SUBHEADER_BYTES];
    *str = (FmvStr){.file = fopen(path, "rb")};
    if (!str->file) {
        return false;
    }

    if (fread(header, 1, sizeof(header), str->file) == sizeof(header)) {
        if (!memcmp(header, mode2Header, 12) && header[15] == 2) {
            str->sectorSize = RAW_BYTES;
        } else if (!memcmp(header, header + 4, 4)) {
            str->sectorSize = MODE2_BYTES;
        }
        if (str->sectorSize && fseek(str->file, 0, SEEK_SET) == 0) {
            return true;
        }
    }
    fclose(str->file);
    str->file = NULL;
    return false;
}

static const uint8_t* Subheader(const FmvStr* str, const uint8_t* sector) {
    return sector + str->sectorSize - MODE2_BYTES;
}

FmvStrResult FmvStr_Next(FmvStr* str, FmvStrFrame* frame) {
    static const uint32_t strMagic = 0x80010160;
    uint8_t sector[RAW_BYTES];
    unsigned count = 0;
    unsigned chunk = 0;
    for (;;) {
        size_t read = fread(sector, 1, str->sectorSize, str->file);
        if (read != str->sectorSize) {
            return !chunk && !read && feof(str->file) && !ferror(str->file)
                       ? FMV_STR_END
                       : FMV_STR_INVALID;
        }
        const uint8_t* sub = Subheader(str, sector);
        const uint8_t* head = sub + XA_SUBHEADER_BYTES;
        if ((sub[2] & XA_AUDIO) || Read32(head) != strMagic) {
            continue;
        }
        if (memcmp(sub, sub + 4, 4) || Read16(head + 4) != chunk) {
            return FMV_STR_INVALID;
        }
        if (!chunk) {
            count = Read16(head + 6);
            frame->number = Read32(head + 8);
            frame->size = Read32(head + 12);
            if (count == 0 || count > FMV_MAX_CHUNKS || frame->number == 0 ||
                frame->size < 8 || frame->size > count * FMV_CHUNK_BYTES ||
                Read16(head + 16) != FMV_WIDTH ||
                Read16(head + 18) != FMV_HEIGHT) {
                return FMV_STR_INVALID;
            }
        } else if (
            Read16(head + 6) != count || Read32(head + 8) != frame->number ||
            Read32(head + 12) != frame->size) {
            return FMV_STR_INVALID;
        }
        memcpy(frame->data + chunk * FMV_CHUNK_BYTES, head + STR_HEADER_BYTES,
               FMV_CHUNK_BYTES);
        if (++chunk == count) {
            return FMV_STR_FRAME;
        }
    }
}

bool FmvStr_NeedsXaTrack(const FmvStr* str) {
    return str->sectorSize == MODE2_BYTES;
}

bool FmvStr_WriteXaTrack(FmvStr* str, FILE* track) {
    long pos = ftell(str->file);
    if (!FmvStr_NeedsXaTrack(str) || pos < 0 ||
        fseek(str->file, 0, SEEK_SET) != 0) {
        return false;
    }
    uint8_t sector[RAW_BYTES];
    memcpy(sector, mode2Header, sizeof(mode2Header));
    bool found = false;
    bool ok = true;
    // Psyz reads 2352-byte sectors. In a stripped stream only the XA sectors
    // need their 16-byte raw prefix restored. They decode to contiguous PCM.
    size_t read;
    while ((read = fread(sector + SYNC_AND_ADDRESS, 1, MODE2_BYTES,
                         str->file)) == MODE2_BYTES) {
        const uint8_t* sub = sector + SYNC_AND_ADDRESS;
        if ((sub[2] & (XA_REALTIME | XA_AUDIO)) != (XA_REALTIME | XA_AUDIO)) {
            continue;
        }
        if (memcmp(sub, sub + 4, 4) || sub[0] != 1 || sub[1] != 1) {
            continue;
        }
        found = true;
        if (fwrite(sector, 1, sizeof(sector), track) != sizeof(sector)) {
            ok = false;
            break;
        }
    }
    ok = ok && found && !read && !ferror(str->file);
    return fseek(str->file, pos, SEEK_SET) == 0 && ok;
}
