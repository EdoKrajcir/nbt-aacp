#pragma once
/* Only the prefix used by io_open. The request lives in a resource manager buffer. */
struct _io_open {
    struct { unsigned reserved[5]; unsigned ioflag; } connect;
};
#define _IO_FLAG_RD 1
#define _IO_FLAG_WR 2
static inline unsigned long long ClockCycles(void) { return __builtin_ia32_rdtsc(); }
