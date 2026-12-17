// SPDX-License-Identifier: AGPL-3.0-or-later
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc.h"

static FILE* OpenFileRead(const char* filename, char* resolved, size_t size) {
#ifdef PC_ASSET_OVERRIDE_DIR
    const size_t dataDirLen = sizeof(SOTN_DATA_DIR) - 1;
    if (!strncmp(filename, SOTN_DATA_DIR "/", dataDirLen + 1)) {
        snprintf(resolved, size, "%s/%s", PC_ASSET_OVERRIDE_DIR,
                 filename + dataDirLen + 1);
        FILE* file = fopen(resolved, "rb");
        if (file != NULL) {
            return file;
        }
    }
#endif
    snprintf(resolved, size, "%s", filename);
    FILE* file = fopen(filename, "rb");
#ifdef __SWITCH__
    // Some disc extractors retain the ISO 9660 trailing dot.
    if (!file) {
        size_t len = strlen(resolved);
        if (len && len == strlen(filename) && resolved[len - 1] != '.' && len + 1 < size) {
            resolved[len] = '.';
            resolved[len + 1] = '\0';
            file = fopen(resolved, "rb");
            if (!file) resolved[len] = '\0';
        }
    }
#endif
    return file;
}

// 1 when the disc data folder is there (its first file, the title)
bool Io_DataPresent(void) {
    char resolved[1024];
    FILE* f = OpenFileRead(SOTN_DATA_DIR "/BIN/F_TITLE0.BIN", resolved,
                           sizeof(resolved));
    if (f) {
        fclose(f);
    }
    return f != NULL;
}

bool Io_FileExists(const char* filename) {
    char resolved[1024];
    FILE* f = OpenFileRead(filename, resolved, sizeof(resolved));
    if (f) {
        fclose(f);
    }
    return f != NULL;
}

struct FileAsStringCbParams {
    bool (*callback)(const struct FileAsString*);
    void* param;
};
static bool _FileAsStringCb(const struct FileOpenRead* f) {
    void* content = malloc(f->length + 1);
    if (!content) {
        ERRORF("unable to allocate %d bytes for '%s'", f->length, f->filename);
        fclose(f);
        return false;
    }

    size_t bytesread = fread(content, 1, f->length, f->file);
    if (bytesread != f->length) {
        ERRORF("unable to read %d bytes for '%s'", f->length, f->filename);
        fclose(f);
        free(content);
        return false;
    }
    ((char*)content)[f->length] = '\0';

    struct FileAsStringCbParams* p = (struct FileAsStringCbParams*)f->param;
    struct FileAsString fc = {
        .filename = f->filename,
        .content = (const char*)content,
        .length = f->length + 1,
        .param = p->param,
    };
    bool r = p->callback(&fc);
    free(content);
    return true;
}

struct FileUseContentCbParams {
    bool (*callback)(const struct FileUseContent*);
    void* param;
};
static bool _FileUseContentCb(const struct FileOpenRead* f) {
    void* content = malloc(f->length);
    if (!content) {
        ERRORF("unable to allocate %d bytes for '%s'", f->length, f->filename);
        return false;
    }

    size_t bytesread = fread(content, 1, f->length, f->file);
    if (bytesread != f->length) {
        ERRORF("unable to read %d bytes for '%s'", f->length, f->filename);
        free(content);
        return false;
    }

    struct FileAsStringCbParams* p = (struct FileAsStringCbParams*)f->param;
    struct FileUseContent fc = {
        .filename = f->filename,
        .content = content,
        .length = f->length,
        .param = p->param,
    };
    bool r = p->callback(&fc);
    free(content);
    return r;
};

// Simply open a binary file and pass the handler to a reader callback by
// performing error handling and ensuring the file always gets closed.
// The callback will receive file name and file size, it will need to return
// true if successful.
bool FileOpenRead(
    bool (*cb)(const struct FileOpenRead*), const char* filename, void* param) {
    char resolved[1024];
    PerfLog_IoBegin();
    FILE* f = OpenFileRead(filename, resolved, sizeof(resolved));
    INFOF("open '%s'", resolved);
    if (f == NULL) {
        ERRORF("unable to open '%s'", filename);
        PerfLog_IoEnd(0);
        return false;
    }
    fseek(f, 0, SEEK_END);
    size_t len = ftell(f);
    fseek(f, 0, SEEK_SET);

    struct FileOpenRead s = {
        .filename = resolved,
        .file = f,
        .length = len,
        .param = param,
    };
    bool r = cb(&s);
    fclose(f);
    PerfLog_IoEnd((long)len);
    return r;
}

// Read the content of a binary file into the specified buffer by maxlen bytes.
// The number of read bytes is returned; a negative value represents a failure.
int FileReadToBuf(const char* filename, void* dst, int offset, size_t maxlen) {
    char resolved[1024];
    PerfLog_IoBegin();
    FILE* f = OpenFileRead(filename, resolved, sizeof(resolved));
    INFOF("open '%s'", resolved);
    if (f == NULL) {
        ERRORF("unable to open '%s'", filename);
        PerfLog_IoEnd(0);
        return -1;
    }
    fseek(f, offset, SEEK_SET);
    size_t bytesRead = fread(dst, 1, maxlen, f);
    fclose(f);
    PerfLog_IoEnd((long)bytesRead);
    return (int)(bytesRead);
}

// Read the content of a file as a null-terminated string and pass it to
// the specified callback. The function will take care of both validation
// and allocation of the unmanaged resources.
// The callback needs to return true if the operation is successful.
bool FileAsString(bool (*cb)(const struct FileAsString* file),
                  const char* filename, void* param) {
    struct FileAsStringCbParams p = {cb, param};
    return FileOpenRead(_FileAsStringCb, filename, &p);
}

// Read the specified file into a buffer and pass it to the specified callback.
// The function will take care of both validation and deallocation.
// The callback needs to return true if the operation is successful.
bool FileUseContent(bool (*cb)(const struct FileUseContent* file, void* param),
                    const char* filename, void* param) {
    struct FileUseContentCbParams p = {cb, param};
    return FileOpenRead(_FileUseContentCb, filename, &p);
}
