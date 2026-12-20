/* stubs.c - RetroCE's own code, MIT licence. What PicoDrive's core (pico/) wants from the parts RetroCE leaves out:
   the 32X (built with NO_32X), the Mega-CD (pico/cd), the Sega Pico (pico/pico), the SVP chip (Virtua Racing),
   MP3/OGG CD audio, and the platform functions a frontend gives (memory maps, the log). Every one of these is reached
   only behind a PicoIn.AHW check (PAHW_32X/MCD/PICO/SVP) that can never be set here: mdrun.cpp refuses those media,
   so the stubs only have to link. The 32X gap list follows daizu-coder's PopSG port (CE/ce_32x_stub.c). */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "pico/pico_int.h"
#include "pico/memory.h"
#include "pico/cd/cd_parse.h"
#include "pico/cd/megasd.h"

/* --- platform --- */
void lprintf(const char *fmt, ...) { (void)fmt; }

void *plat_mmap(unsigned long addr, size_t size, int need_exec, int is_fixed)
{
  (void)need_exec;
  if (is_fixed && addr != 0)
    return NULL;
  return calloc(1, size);   /* mmap's anonymous memory comes zeroed */
}

void *plat_mremap(void *ptr, size_t oldsize, size_t newsize)
{
  void *p = realloc(ptr, newsize);
  if (p != NULL && newsize > oldsize)
    memset((char *)p + oldsize, 0, newsize - oldsize);
  return p;
}

void plat_munmap(void *ptr, size_t size) { (void)size; free(ptr); }

void emu_32x_startup(void) {}

#ifdef _MSC_VER
double round(double x) { return x < 0 ? -floor(-x + 0.5) : floor(x + 0.5); }   /* not in VS2005's C library */
#endif
#ifdef UNDER_CE
int z_errno;   /* zlib with NO_ERRNO_H on CE (zutil.h) */
void perror(const char *s) { (void)s; }
char *strerror(int errnum) { (void)errnum; return ""; }
#endif

/* --- 32X (NO_32X) --- */
unsigned int p32x_event_times[5];
int (*PicoScan32xBegin)(unsigned int num);
int (*PicoScan32xEnd)(unsigned int num);
void Pico32xStartup(void) {}
void Pico32xShutdown(void) {}
void Pico32xPrepare(void) {}
void p32x_sync_sh2s(unsigned int m68k_target) { (void)m68k_target; }
void p32x_update_rom_bank(u32 target) { (void)target; }
void PicoDrawSetOutFormat32x(pdso_t which, int use_32x_line_mode) { (void)which; (void)use_32x_line_mode; }
void PicoDrawSetOutBuf32X(void *dest, int increment) { (void)dest; (void)increment; }
/* memory.c ends its I/O area decoding here for any cartridge: an unclaimed address reads the floating bus */
u32 PicoRead8_32x(u32 a) { return (u8)PicoRead16_floating(a); }
u32 PicoRead16_32x(u32 a) { return PicoRead16_floating(a); }
void PicoWrite8_32x(u32 a, u32 d) { (void)a; (void)d; }
void PicoWrite16_32x(u32 a, u32 d) { (void)a; (void)d; }

/* --- Mega-CD --- */
mcd_state *Pico_mcd;
struct megasd Pico_msd;
M68K_CONTEXT PicoCpuFS68k;
unsigned int SekCycleCntS68k, SekCycleAimS68k;
u32 pcd_base_address;
unsigned int pcd_event_times[PCD_EVENT_COUNT];
short cdda_out_buffer[2*1152];
uptr s68k_read8_map  [0x1000000 >> M68K_MEM_SHIFT];
uptr s68k_read16_map [0x1000000 >> M68K_MEM_SHIFT];
uptr s68k_write8_map [0x1000000 >> M68K_MEM_SHIFT];
uptr s68k_write16_map[0x1000000 >> M68K_MEM_SHIFT];
PICO_INTERNAL void PicoCreateMCD(unsigned char *bios_data, int bios_size) { (void)bios_data; (void)bios_size; }
PICO_INTERNAL void PicoInitMCD(void) {}
PICO_INTERNAL void PicoExitMCD(void) {}
PICO_INTERNAL void PicoPowerMCD(void) {}
PICO_INTERNAL int  PicoResetMCD(void) { return 0; }
PICO_INTERNAL void PicoFrameMCD(void) {}
PICO_INTERNAL void PicoMCDPrepare(void) {}
PICO_INTERNAL void PicoMemSetupCD(void) {}
void pcd_state_loaded(void) {}
void pcd_pcm_update(s32 *buffer, int length, int stereo) { (void)buffer; (void)length; (void)stereo; }
void pcd_pcm_write(unsigned int a, unsigned int d) { (void)a; (void)d; }
void DmaSlowCell(u32 source, u32 a, int len, unsigned char inc) { (void)source; (void)a; (void)len; (void)inc; }
int  cdc_context_save(unsigned char *state) { (void)state; return 0; }
int  cdc_context_load(unsigned char *state) { (void)state; return 0; }
int  cdc_context_load_old(unsigned char *state) { (void)state; return 0; }
int  cdd_context_save(unsigned char *state) { (void)state; return 0; }
int  cdd_context_load(unsigned char *state) { (void)state; return 0; }
int  cdd_context_load_old(unsigned char *state) { (void)state; return 0; }
int  gfx_context_save(unsigned char *state) { (void)state; return 0; }
int  gfx_context_load(const unsigned char *state) { (void)state; return 0; }
int  cdd_load(const char *filename, int type) { (void)filename; (void)type; return -1; }
int  cdd_unload(void) { return 0; }
cd_data_t *chd_parse(const char *fname) { (void)fname; return NULL; }
cd_data_t *cue_parse(const char *fname) { (void)fname; return NULL; }
void cdparse_destroy(cd_data_t *data) { (void)data; }
PICO_INTERNAL_ASM void wram_2M_to_1M(unsigned char *m) { (void)m; }
PICO_INTERNAL_ASM void wram_1M_to_2M(unsigned char *m) { (void)m; }
void mp3_start_play(void *f, int pos) { (void)f; (void)pos; }
void mp3_update(s32 *buffer, int length, int stereo) { (void)buffer; (void)length; (void)stereo; }
void ogg_start_play(void *f_, int sample_offset) { (void)f_; (void)sample_offset; }
void ogg_stop_play(void) {}
void ogg_update(s32 *buffer, int length, int stereo) { (void)buffer; (void)length; (void)stereo; }

/* --- Sega Pico --- */
picohw_state PicoPicohw;
PICO_INTERNAL void PicoInitPico(void) {}
PICO_INTERNAL void PicoReratePico(void) {}
PICO_INTERNAL int  PicoPicoIrqAck(int level) { (void)level; return 0; }
PICO_INTERNAL void PicoMemSetupPico(void) {}
PICO_INTERNAL void PicoPicoPCMUpdate(short *buffer, int length, int stereo) { (void)buffer; (void)length; (void)stereo; }
PICO_INTERNAL int  PicoPicoPCMSave(void *buffer, int length) { (void)buffer; (void)length; return 0; }
PICO_INTERNAL void PicoPicoPCMLoad(void *buffer, int length) { (void)buffer; (void)length; }

/* --- SVP (Virtua Racing) --- */
svp_t *svp;
void PicoSVPInit(void) {}
void PicoSVPStartup(void) {}
void PicoSVPMemSetup(void) {}
