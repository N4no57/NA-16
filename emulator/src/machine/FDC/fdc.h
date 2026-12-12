#ifndef NA_16_FDC_H
#define NA_16_FDC_H

#include <stdint.h>
#include <stdio.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;

typedef struct
{
    bool inserted;
    bool write_protected;

    u16 cylinders;
    u16 heads;
    u16 sectors_per_track;

    FILE* image;
} FloppyDrive;

#define STATUS_BUSY            = 0x0001
#define STATUS_ERROR           = 0x0002
#define STATUS_DISK_PRESENT    = 0x0004
#define STATUS_WRITE_PROTECTED = 0x0008

enum {
    FDC_OK = 0,
    FDC_NOT_READY,
    FDC_SEEK_ERROR,
    FDC_BAD_SECTOR,
    FDC_WRITE_PROTECT,
    FDC_INVALID_COMMAND
}; // result

typedef struct {
    u16 status;
    u16 result;

    u16 cylinders;
    u16 heads;
    u16 sectors_per_track;

    u16 buffer_adr;
    u16 buffer_page;

    u16 current_cylinder;

    bool busy;

    u32 operation_ticks;
    enum {
        NONE,
        READ,
        WRITE,
        SEEK,
        RECALIBRATE
    } current_command;

    FloppyDrive *drive;
} FloppyController;

#endif //NA_16_FDC_H
