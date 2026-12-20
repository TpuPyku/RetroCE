// rbind.h - RetroCE's own code, MIT licence (LICENSE-MIT): the gamepad's buttons set on the screen «Кнопки» (pure,
// test_retroce). Each console's buttons (rows) bound to the pad's buttons (masks of RPadState.buttons, rcontrols.h
// PadMap); kept as the RetroCE.ini keys (pad_a=1,4 ...): the global binding in RetroCE.ini beside the exe, a game's own
// in <the ROM's folder>saves\<name>.pad (the same keys, that console's only), used instead of the global one.
#ifndef RBIND_H
#define RBIND_H

#include "rcontrols.h"

enum Console { CON_NES, CON_MD, kConsoles };

// a console's button: its name (A, B, Start, Select, Menu...), its RetroCE.ini key, its PadMap field
struct BindRow { const char* name; const char* key; unsigned long PadMap::*field; };
enum { kBindRowsMax = 9 };
int  BindRows(int console, const BindRow** rows);              // the console's rows (NES 5, Mega Drive 9)

void MaskText(unsigned long mask, char* out, int cap);         // ButtonMask's inverse: "1,4", "home,13"; 0 - ""
void PadMapRead(PadMap* m, const char* text);                  // the keys there applied on top of m
bool PadMapWrite(const PadMap& m, int console, char* text, int cap);   // the console's keys set in the ini text
bool PadMapFor(PadMap* m, const char* global, const char* game);       // defaults, global, the game's (true: used)

void BindSet(PadMap* m, int console, int row, int bit);        // the row gets that one pad button (bit; RPAD_HOME)
void BindReset(PadMap* m, int console);                        // the console's rows back to the defaults

// waiting for a pad button's press: the buttons held when it began count only once let go; kBindMs - given up
enum { kBindMs = 10000, BIND_WAIT = -1, BIND_TIMEOUT = -2 };
struct BindWait { unsigned long held; int leftMs; };
void BindWaitStart(BindWait* w, unsigned long buttons);
int  BindWaitStep(BindWait* w, unsigned long buttons, int dtMs);   // the pressed button's bit, BIND_WAIT, BIND_TIMEOUT

#endif
