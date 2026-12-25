// rmedia.h - RetroCE's own code, MIT licence (LICENSE-MIT): the library's covers and descriptions. A worker thread
// takes them for the games on the screen: from <the ROM's folder>media\<name>.bmp and .txt, else from the internet
// (rlib.h: libretro-thumbnails, Wikipedia) and keeps them there. An empty file: looked for, none (delete it to look
// again); the player's own picture (BMP or PNG inside) or text may lie there too.
#pragma once
#include <windows.h>

enum { kCoverW = 84, kCoverH = 112, kMediaText = 400 };

struct MediaAsk { const wchar_t* path; int con; };   // a game on the screen: its ROM, its platform (LC_*)

void MediaStart(bool online, void (*log)(const char* fmt, ...));
void MediaWant(const MediaAsk* a, int n);            // the games on the screen now; 0 - none (a game runs): it rests
LONG MediaVersion();                                 // changes when something of them has come
// The game's cover copied to dst (0x00RRGGBB, `stride` pixels a row) and its description ("" none yet or at all).
// true: there is a cover
bool MediaGet(const wchar_t* path, DWORD* dst, int stride, wchar_t* text);
