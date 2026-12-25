// rlib.h - RetroCE's own code, MIT licence (LICENSE-MIT): the library - the games by platform, six on the screen (two
// columns), each with its cover and a description when there is internet (the user 2026-12-25). Pure (test_retroce):
// a game's platform and title by its file, the grid's cursor, where the covers are (libretro-thumbnails: No-Intro
// names) and which of Wikipedia's articles is the game's.
#ifndef RLIB_H
#define RLIB_H

#include <stddef.h>
#include "rcontrols.h"

enum { LC_NES, LC_MD, LC_SMS, LC_GG, LC_COUNT };
int            LibConsole(const char* lowerName);   // by the file's extension
const wchar_t* LibConsoleName(int con);

// "Addams Family, The (USA)" -> base "Addams Family, The", title "The Addams Family"
void LibBase(const wchar_t* name, wchar_t* out, int cap);
void LibTitle(const wchar_t* name, wchar_t* out, int cap);

// ---- the grid: kLibCols x kLibRows on the screen, scrolled by rows
enum { kLibCols = 2, kLibRows = 3, kLibPage = kLibCols * kLibRows };
int LibMove(int sel, int n, ListMove m, int* tab);   // the new cursor; *tab -1 / 1: past the edge - another platform
int LibRows(int n);
int LibTop(int sel, int n, int topRow);              // the first row shown keeping sel on the screen

// ---- the cover's address: the file's own name first, then its title with the usual regions (a file named otherwise)
enum { kLibNames = 6 };
bool LibCoverPath(int con, const char* name, const char* base, int try_, bool mirror, char* path, int cap);   // UTF-8
const char* LibCoverHost(bool mirror);

// ---- the description: Wikipedia, Russian first (en: English), the game's article picked out of the search's answer
void LibWikiPath(const char* title, bool en, char* path, int cap);
bool LibWikiPick(const char* json, const wchar_t* title, bool en, wchar_t* out, int cap);   // its first sentences

#endif
