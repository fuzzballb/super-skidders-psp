// Just enough of Windows to compile the PC game's renderer on Linux, without a window (see bake.c)
#pragma once
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
typedef int BOOL; typedef unsigned DWORD; typedef void *HANDLE, *HMODULE; typedef union { long long QuadPart; } LARGE_INTEGER;
#define WINAPI
#define MAX_PATH 260
#define MB_ICONERROR 0
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define GENERIC_READ 0
#define FILE_SHARE_READ 0
#define OPEN_EXISTING 0
#define PAGE_READONLY 0
#define FILE_MAP_READ 0
static int QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000000000; return 1; }
static int QueryPerformanceCounter(LARGE_INTEGER *f) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); f->QuadPart = t.tv_sec * 1000000000ll + t.tv_nsec; return 1; }
static void MessageBoxA(void *a, const char *t, const char *b, int c) { fprintf(stderr, "%s\n", t); }
#define ExitProcess exit
static HANDLE CreateFileA(const char *p, int a, int b, void *c, int d, int e, void *f) { int h = open(p, O_RDONLY); return h < 0 ? INVALID_HANDLE_VALUE : (HANDLE)(size_t)h; }
static HANDLE CreateFileMappingA(HANDLE h, void *a, int b, int c, int d, void *e) { return h; }
static void *MapViewOfFile(HANDLE h, int a, int b, int c, int d) { struct stat s; fstat((int)(size_t)h, &s); return mmap(0, s.st_size, PROT_READ, MAP_PRIVATE, (int)(size_t)h, 0); }
void (*eglGetProcAddress(const char *))(void);
#define wglGetProcAddress eglGetProcAddress
#define GetModuleHandleA(n) 0
#define GetProcAddress(l, n) eglGetProcAddress(n)
#ifndef APIENTRY
#define APIENTRY
#endif
// two of the game's names already mean something on Linux
#define nice nice_
#define stat stat_
