/* ce_compat.h - RetroCE: forced into QuickNES on Windows CE (/FI): CE's <cstring> leaves memset out of std:: */
#ifndef RETROCE_CE_COMPAT_H
#define RETROCE_CE_COMPAT_H
#include <string.h>
#ifdef __cplusplus
namespace std { using ::memset; using ::memcpy; }
#endif
#endif
