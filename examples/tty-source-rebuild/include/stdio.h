#ifndef CELLSEED_TTY_REBUILD_STDIO_H
#define CELLSEED_TTY_REBUILD_STDIO_H
// Declarations only. GCC may fold a simple printf into standard puts.
extern "C" int printf(const char *, ...);
extern "C" int puts(const char *);
#endif
