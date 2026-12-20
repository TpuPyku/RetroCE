// rfile.h - RetroCE's own code, MIT licence (LICENSE-MIT): whole-file read and write for both cores' runners
#pragma once
#include <windows.h>

unsigned char* RFileRead(const wchar_t* path, long cap, long* len);   // malloc'd; NULL: none, or bigger than cap
bool RFileWrite(const wchar_t* path, const void* data, long len);
void RFilePath(wchar_t* out, const wchar_t* base, const wchar_t* ext);   // out[MAX_PATH] = base + ext
