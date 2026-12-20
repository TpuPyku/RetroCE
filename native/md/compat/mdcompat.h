/* mdcompat.h - RetroCE's own code, MIT licence. Forced (/FI) into every PicoDrive C file: what VS2005's C compiler
   and library lack - C99 inline, round() and on Windows CE perror() and strerror() (defined in stubs.c) */
#ifndef RETROCE_MDCOMPAT_H
#define RETROCE_MDCOMPAT_H
#ifndef __cplusplus
#define inline __inline
#endif
double round(double x);
#ifdef UNDER_CE
void perror(const char *s);
char *strerror(int errnum);
#endif
#endif
