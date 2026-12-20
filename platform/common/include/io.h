#pragma once
#include <dirent.h>
#include <unistd.h>
#include <string.h>

// Current libfat can return one UTF-8 long filename containing up to 256
// UCS-2 characters (768 bytes).  The old 256-byte buffers were too small for
// long Hangul and Japanese FAT names.
#define MAX_FILENAME_LEN 768

enum FsPathType {
    FS_PATH_UNKNOWN = -1,
    FS_PATH_FILE = 0,
    FS_PATH_DIRECTORY = 1,
};

struct FileHandle;

#ifdef C_IO_FUNCTIONS

#define DirStruct DIR

struct FileHandle {
    FILE* file;
    char* filename;
    char flags[10];
    bool writeFailed;
};

#else
struct DirStruct;
#endif

void        fs_init();
FileHandle* file_open(const char*, const char*);    // Returns NULL if error occurs
const char* file_getPath(FileHandle*);
#ifdef C_IO_FUNCTIONS
bool        file_close(FileHandle*);
bool        file_flush(FileHandle*);
#else
void        file_close(FileHandle*);
void        file_flush(FileHandle*);
#endif
void        file_read(void*, int, int, FileHandle*);
void        file_write(const void*, int, int, FileHandle*);
void        file_gets(char*, int, FileHandle*);
void        file_putc(char, FileHandle*);

int         file_tell(FileHandle*);
void        file_seek(FileHandle*, int, int);
int         file_getSize(FileHandle*);
void        file_setSize(FileHandle*, size_t);

void        file_printf(FileHandle*, const char*, ...);

bool        file_exists(const char* filename);

void        fs_deleteFile(const char* filename);

struct dirent* fs_readdir(); // reads from current working directory

void        fs_getcwd(char*, size_t);
void        fs_chdir(const char*);
int         fs_getPathType(const char*);
void        fs_closeDirectory();
void        fs_cacheDirectoryAliases();
