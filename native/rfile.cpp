// rfile.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): whole-file read and write (rfile.h)
#include <stdio.h>
#include <stdlib.h>
#include "rfile.h"

unsigned char* RFileRead(const wchar_t* path, long cap, long* len)
{
    HANDLE f = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    DWORD size = GetFileSize(f, NULL), got = 0;
    unsigned char* data = size && size <= (DWORD)cap ? (unsigned char*)malloc(size) : NULL;
    if (data && (!ReadFile(f, data, size, &got, NULL) || got != size)) {
        free(data);
        data = NULL;
    }
    CloseHandle(f);
    *len = (long)size;
    return data;
}

bool RFileWrite(const wchar_t* path, const void* data, long len)
{
    HANDLE f = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD put = 0;
    if (f == INVALID_HANDLE_VALUE)
        return false;
    bool ok = WriteFile(f, data, (DWORD)len, &put, NULL) && put == (DWORD)len;
    CloseHandle(f);
    return ok;
}

void RFilePath(wchar_t* out, const wchar_t* base, const wchar_t* ext)
{
    _snwprintf(out, MAX_PATH, L"%s%s", base, ext);
    out[MAX_PATH - 1] = 0;
}
