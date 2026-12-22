// What of libnx source/extract.cpp uses, for its test on a PC (../nsz_test.cpp, built with -fpermissive): the ciphers of the
// loader's own PC test (loader/tests/nsp_pc.h). No game card, and no SHA-256: nothing tested here asks for them.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include "../../../loader/tests/nsp_pc.h"

typedef u32 Result;
typedef struct { int x; } Service, FsDeviceOperator, FsFileSystem;
typedef struct { Service s; } FsStorage;
typedef struct { u32 value; } FsGameCardHandle;
typedef struct { int x; } Sha256Context;
enum { FsGameCardPartition_Secure = 1, FsCreateOption_BigFile = 1 };
#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)
#define R_MODULE(rc) ((rc) & 0x1FF)
#define R_DESCRIPTION(rc) ((rc) >> 9 & 0x1FFF)
template <class... A> Result fsOpenDeviceOperator(A...) { return 1; }
template <class... A> Result fsDeviceOperatorIsGameCardInserted(A...) { return 1; }
template <class... A> Result fsDeviceOperatorGetGameCardHandle(A...) { return 1; }
template <class... A> Result fsOpenGameCardFileSystem(A...) { return 1; }
template <class... A> Result fsStorageGetSize(A...) { return 1; }
template <class... A> Result fsStorageRead(A...) { return 1; }
template <class... A> Result fsFsCreateFile(A...) { return 1; }
#define serviceDispatchIn(...) ((void)out, (void)in, (Result)1)
enum { Module_Libnx = 345, LibnxError_NotFound = 2 };
#define MAKERESULT(module, description) ((module) | (description) << 9)
inline FsFileSystem* fsdevGetDeviceFileSystem(const char*) { return nullptr; }
template <class... A> void fsStorageClose(A...) {}
template <class... A> void fsDeviceOperatorClose(A...) {}
template <class... A> void fsFsClose(A...) {}
inline Service* fsGetServiceSession() { return nullptr; }
template <class... A> void sha256ContextCreate(A...) {}
template <class... A> void sha256ContextUpdate(A...) {}
template <class... A> void sha256ContextGetHash(A...) {}
