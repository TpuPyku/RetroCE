// sndout.cpp - RetroCE's own code, MIT licence (LICENSE-MIT): the sound card (sndout.h; DoomCE's, fed from a ring)
#include <windows.h>
#include <mmsystem.h>
#include <string.h>
#include "sndout.h"
#include "nesrun.h"

enum { kBufs = 6, kBufLen = 512 };   // ~23 ms each, ~140 ms queued

static HWAVEOUT         s_wo;
static HANDLE           s_ev, s_thr;
static volatile bool    s_quit, s_mute = true;
static CRITICAL_SECTION s_cs;
static bool             s_csOk;
static SRing*           s_ring;
static WAVEHDR          s_hdr[kBufs];
static short            s_buf[kBufs][kBufLen];

void SndLock()
{
    if (s_csOk)
        EnterCriticalSection(&s_cs);
}

void SndUnlock()
{
    if (s_csOk)
        LeaveCriticalSection(&s_cs);
}

void SndMute(bool on)
{
    SndLock();
    s_mute = on;
    if (on)
        SRingInit(s_ring);
    SndUnlock();
}

static void Fill(WAVEHDR& h)
{
    SndLock();
    if (s_mute)
        memset(h.lpData, 0, kBufLen * 2);
    else
        SRingTake(s_ring, (short*)h.lpData, kBufLen);
    SndUnlock();
    waveOutWrite(s_wo, &h, sizeof(h));
}

static bool Card()   // the card opened, its buffers queued
{
    WAVEFORMATEX f;
    memset(&f, 0, sizeof(f));
    f.wFormatTag = WAVE_FORMAT_PCM;
    f.nChannels = 1;
    f.nSamplesPerSec = kNesRate;
    f.wBitsPerSample = 16;
    f.nBlockAlign = 2;
    f.nAvgBytesPerSec = kNesRate * 2;
    if (waveOutOpen(&s_wo, WAVE_MAPPER, &f, (DWORD)(UINT_PTR)s_ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        s_wo = NULL;
        return false;
    }
    for (int i = 0; i < kBufs; i++) {
        s_hdr[i].lpData = (LPSTR)s_buf[i];
        s_hdr[i].dwBufferLength = kBufLen * 2;
        waveOutPrepareHeader(s_wo, &s_hdr[i], sizeof(WAVEHDR));
        Fill(s_hdr[i]);
    }
    return true;
}

static DWORD WINAPI Pump(LPVOID)
{
    if (!Card())
        return 0;
    while (!s_quit) {
        WaitForSingleObject(s_ev, 200);
        for (int i = 0; i < kBufs && !s_quit; i++)
            if (s_hdr[i].dwFlags & WHDR_DONE)
                Fill(s_hdr[i]);
    }
    return 0;
}

void SndOpen(SRing* ring)
{
    InitializeCriticalSection(&s_cs);
    s_csOk = true;
    s_ring = ring;
    SRingInit(ring);
    s_ev = CreateEvent(NULL, FALSE, FALSE, NULL);
    s_thr = s_ev ? CreateThread(NULL, 0, Pump, NULL, 0, NULL) : NULL;
    if (s_thr)
        SetThreadPriority(s_thr, THREAD_PRIORITY_ABOVE_NORMAL);
}

void SndClose()
{
    if (!s_thr)
        return;
    s_quit = true;
    SetEvent(s_ev);
    WaitForSingleObject(s_thr, 2000);
    CloseHandle(s_thr);
    s_thr = NULL;
    if (s_wo) {
        waveOutReset(s_wo);
        for (int i = 0; i < kBufs; i++)
            waveOutUnprepareHeader(s_wo, &s_hdr[i], sizeof(WAVEHDR));
        waveOutClose(s_wo);
        s_wo = NULL;
    }
    CloseHandle(s_ev);
}
