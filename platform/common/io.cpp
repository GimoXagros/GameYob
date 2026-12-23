#include <unistd.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <sys/stat.h>
#include <string>
#include <vector>
#include "io.h"

#ifdef DS
#include <fat.h>
#include "text.h"
#endif


#ifdef C_IO_FUNCTIONS

DIR* directory = 0;

#ifdef DS
struct FatAlias {
    std::string longName;
    std::string shortName;
};

static std::vector<FatAlias> fatAliases;

static bool cachedFatAlias(const char* filename, char* openedPath,
                           size_t openedPathCapacity) {
    // Short names belong to one directory. An explicit path must resolve
    // its own alias via FAT_getShortNameFor, never the chooser's cache.
    if (strpbrk(filename, "/\\:"))
        return false;
    for (size_t i = 0; i < fatAliases.size(); i++) {
        if (fatAliases[i].longName != filename &&
                !textEquivalent(fatAliases[i].longName.c_str(), filename))
            continue;

        const std::string& openName = fatAliases[i].shortName.empty() ?
            fatAliases[i].longName : fatAliases[i].shortName;
        const size_t openLength = openName.size();
        if (openLength >= openedPathCapacity)
            return false;
        memcpy(openedPath, openName.c_str(), openLength + 1);
        return true;
    }
    return false;
}

static FILE* openFatAlias(const char* filename, const char* params,
                          char* openedPath, size_t openedPathCapacity) {
    if (!filename || !params || !openedPath || !openedPathCapacity)
        return NULL;

    // Writable saves must resolve against the current directory entry, not
    // a chooser cache that may predate a failed open and retry.
    if (!strchr(params, '+') && cachedFatAlias(filename, openedPath, openedPathCapacity)) {
        FILE* cached = fopen(openedPath, params);
        if (cached)
            return cached;
    }

    char shortName[FAT_SHORT_FILE_NAME_MAX + 1];
    if (!FAT_getShortNameFor(filename, shortName) || !shortName[0])
        return NULL;

    const char* slash = strrchr(filename, '/');
    const size_t prefixLength = slash ?
        static_cast<size_t>(slash - filename) + 1 : 0;
    const size_t shortLength = strlen(shortName);
    if (prefixLength + shortLength >= openedPathCapacity)
        return NULL;

    if (prefixLength)
        memcpy(openedPath, filename, prefixLength);
    memcpy(openedPath + prefixLength, shortName, shortLength + 1);
    return fopen(openedPath, params);
}
#endif

FileHandle* file_open(const char* filename, const char* params) {
    if (!filename || !params)
        return NULL;

    char openedPath[MAX_FILENAME_LEN];
    strncpy(openedPath, filename, sizeof(openedPath) - 1);
    openedPath[sizeof(openedPath) - 1] = '\0';

    FILE* file = fopen(openedPath, params);
#ifdef DS
    // FatFs exposes UTF-8 LFNs, but a few DSi launchers and legacy FAT images
    // still fail to reopen an LFN returned by readdir().  Resolve the same
    // directory entry through its ASCII 8.3 alias before reporting failure.
    // Binary save creation checked the exact path for absence; a cached
    // alias could instead truncate a different, pre-existing file.
    if (!file && strcmp(params, "wb") != 0 && params[0] != 'a')
        file = openFatAlias(filename, params, openedPath,
                            sizeof(openedPath));
#endif
    if (!file)
        return NULL;

    FileHandle* h = (FileHandle*)malloc(sizeof(FileHandle));
    if (!h) {
        fclose(file);
        return NULL;
    }
    h->filename = (char*)malloc(strlen(openedPath)+1);
    if (!h->filename) {
        fclose(file);
        free(h);
        return NULL;
    }
    strcpy(h->filename, openedPath);
    h->file = file;
    h->writeFailed = false;

    strncpy(h->flags, params, sizeof(h->flags) - 1);
    h->flags[sizeof(h->flags) - 1] = '\0';
    return h;
}

const char* file_getPath(FileHandle* h) {
    return h ? h->filename : NULL;
}

bool file_close(FileHandle* h) {
    if (!h)
        return false;
    const bool closed = h->file && fclose(h->file) == 0 && !h->writeFailed;
    free(h->filename);
    free(h);
    return closed;
}
bool file_flush(FileHandle* h) {
    if (!h || !h->file)
        return false;
    const bool ok = fflush(h->file) == 0 && !ferror(h->file) && !h->writeFailed;
    // Retry pending SRAM from its original offset on the next sync.
    if (!ok)
        clearerr(h->file);
    h->writeFailed = false;
    return ok;
}
void file_read(void* buf, int bs, int size, FileHandle* h) {
    if (h && h->file && buf && bs > 0 && size > 0)
        fread(buf, bs, size, h->file);
}
void file_write(const void* buf, int bs, int size, FileHandle* h) {
    if (h && h->file && !h->writeFailed && bs > 0 && size > 0)
        h->writeFailed = !buf || fwrite(buf, bs, size, h->file) != (size_t)size;
}
void file_gets(char* buf, int size, FileHandle* h) {
    if (!buf || size <= 0)
        return;
    if (!h || !h->file || !fgets(buf, size, h->file))
        buf[0] = '\0';
}
void file_putc(char c, FileHandle* h) {
    if (h && h->file && !h->writeFailed)
        h->writeFailed = fputc(c, h->file) == EOF;
}

void file_rewind(FileHandle* h) {
    if (h && h->file)
        rewind(h->file);
}
int file_tell(FileHandle* h) {
    return h && h->file ? ftell(h->file) : -1;
}
void file_seek(FileHandle* h, int pos, int flags) {
    if (h && h->file && fseek(h->file, pos, flags) != 0)
        h->writeFailed = true;
}
int file_getSize(FileHandle* h) {
    if (!h || !h->file)
        return 0;
    int pos = ftell(h->file);
    if (pos < 0 || fseek(h->file, 0, SEEK_END) != 0)
        return -1;
    int ret = ftell(h->file);
    return fseek(h->file, pos, SEEK_SET) == 0 ? ret : -1;
}
void file_setSize(FileHandle* h, size_t neededSize) {
    if (!h || !h->file)
        return;
    const int currentSize = file_getSize(h);
    if (currentSize >= 0 && static_cast<size_t>(currentSize) >= neededSize)
        return;
    if (currentSize >= 0 && neededSize <= INT_MAX && !h->writeFailed) {
        file_seek(h, static_cast<int>(neededSize - 1), SEEK_SET);
        file_putc(0, h);
    } else {
        h->writeFailed = true;
    }
    // A FAT seek may already have extended the file even if the write failed.
    // Leave the handle invalid on error so the caller's size check fails.
    const bool written = file_flush(h);
    const bool closed = fclose(h->file) == 0;
    h->file = written && closed ? fopen(h->filename, "r+b") : NULL;
}

void file_printf(FileHandle* h, const char* s, ...) {
    if (!h || !h->file || !s)
        return;
    va_list args;
    va_start(args, s);

    char buf[512];
    vsnprintf(buf, sizeof(buf), s, args);
    va_end(args);

    fputs(buf, h->file);
}

bool file_exists(const char* filename) {
    FileHandle* file = file_open(filename, "rb");
    if (!file)
        return false;
    file_close(file);
    return true;
}

void fs_deleteFile(const char* filename) {
    if (unlink(filename) == 0)
        return;
#ifdef DS
    char aliasPath[MAX_FILENAME_LEN];
    if (cachedFatAlias(filename, aliasPath, sizeof(aliasPath)))
        unlink(aliasPath);
#endif
}


struct dirent* fs_readdir() {
    return directory ? readdir(directory) : NULL;
}

void fs_getcwd(char* dest, size_t maxLen) {
    if (!dest || !maxLen)
        return;
    if (!getcwd(dest, maxLen))
        dest[0] = '\0';
}
void fs_chdir(const char* s) {
    if (!s)
        return;
    if (chdir(s) != 0 && directory != 0)
        return;
#ifdef DS
    fatAliases.clear();
#endif

    char cwd[MAX_FILENAME_LEN];
    if (!getcwd(cwd, MAX_FILENAME_LEN))
        return;

    DIR* replacement = opendir(cwd);
    if (!replacement)
        return;
    if (directory != 0)
        closedir(directory);
    directory = replacement;
}

int fs_getPathType(const char* filename) {
    if (!filename || !*filename)
        return FS_PATH_UNKNOWN;
    struct stat info;
    if (stat(filename, &info) != 0)
        return FS_PATH_UNKNOWN;
    return S_ISDIR(info.st_mode) ? FS_PATH_DIRECTORY : FS_PATH_FILE;
}

void fs_closeDirectory() {
    if (directory != 0) {
        closedir(directory);
        directory = 0;
    }
}

void fs_cacheDirectoryAliases() {
#ifdef DS
    fatAliases.clear();
    if (!directory)
        return;

    rewinddir(directory);
    struct dirent* entry;
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
                strcmp(entry->d_name, "..") == 0)
            continue;
        FatAlias alias;
        alias.longName = entry->d_name;
        char shortName[FAT_SHORT_FILE_NAME_MAX + 1] = "";
        if (FAT_getShortNameFor(entry->d_name, shortName) && shortName[0])
            alias.shortName = shortName;
        fatAliases.push_back(alias);
    }
    rewinddir(directory);
#endif
}

#endif
