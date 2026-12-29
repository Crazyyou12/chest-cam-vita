#include <string.h>
#include <math.h>
#include "audio.h"
#include "sounds.h"
#ifdef __vita__
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
static SceUID lock = -1;
#define LOCK() sceKernelLockMutex(lock, 1, NULL)
#define UNLOCK() sceKernelUnlockMutex(lock, 1)
#else
#define LOCK()
#define UNLOCK()
#endif

#define VOICES 28
#define GRAIN 512
static const short *data;
static struct { int on, at, len, wait, muffled, age; float pos, rate, l, r, low, send; } v[VOICES];
static float echoA[4801], echoB[7433], echoLow;   /* two delays of different lengths bounce off each other */
static int ea, eb, clockv;
static float master = .8f;
void audio_volume(float v) { master = v; }
static float windLow, windSlow, humPhase, gust;
static unsigned noise = 22222;

void audio_play(int id, float vol, float rate, float pan, int muffled, float wait) {
  if (!data || id < 0 || id >= SND_TOTAL || vol < .004f) return;
  LOCK();
  int pick = 0;
  for (int i = 0; i < VOICES; i++) { if (!v[i].on) { pick = i; break; } if (v[i].age < v[pick].age) pick = i; }
  v[pick].on = 1; v[pick].at = SND_OFF[id][0]; v[pick].len = SND_OFF[id][1]; v[pick].pos = 0; v[pick].rate = rate < .1f ? .1f : rate;
  v[pick].wait = (int)(wait*RATE); v[pick].muffled = muffled; v[pick].low = 0; v[pick].age = ++clockv;
  float p = pan < -1 ? -1 : pan > 1 ? 1 : pan;
  v[pick].l = vol*(1 - p*.6f); v[pick].r = vol*(1 + p*.6f);
  v[pick].send = id < SND_STEP ? .42f : muffled ? .35f : .14f;   /* gunshots carry furthest */
  UNLOCK();
}

void audio_mix(short *out, int frames) {
  static float mix[GRAIN*2], wet[GRAIN];
  if (frames > GRAIN) frames = GRAIN;
  memset(mix, 0, sizeof mix); memset(wet, 0, sizeof wet);
  LOCK();
  for (int i = 0; i < VOICES; i++) {
    if (!v[i].on) continue;
    const short *s = data + v[i].at;
    for (int f = 0; f < frames; f++) {
      if (v[i].wait > 0) { v[i].wait--; continue; }
      int k = (int)v[i].pos; if (k >= v[i].len - 1) { v[i].on = 0; break; }
      float u = v[i].pos - k, x = s[k] + (s[k+1] - s[k])*u; v[i].pos += v[i].rate;
      if (v[i].muffled) { v[i].low += (x - v[i].low)*.14f; x = v[i].low; }
      mix[f*2] += x*v[i].l; mix[f*2+1] += x*v[i].r; wet[f] += x*(v[i].l + v[i].r)*.5f*v[i].send;
    }
  }
  UNLOCK();
  for (int f = 0; f < frames; f++) {
    float a = echoA[ea], b = echoB[eb];
    echoLow += ((a + b)*.5f - echoLow)*.35f;
    echoA[ea] = wet[f] + echoLow*.46f; echoB[eb] = wet[f]*.7f + a*.38f;
    if (++ea >= 4801) ea = 0;
    if (++eb >= 7433) eb = 0;
    /* the empty building: wind through broken windows and a low electrical hum */
    noise = noise*1103515245u + 12345u; float n = (float)((int)(noise >> 16) - 32768);
    windLow += (n - windLow)*.035f; windSlow += (windLow - windSlow)*.004f;
    gust += .25f/RATE; if (gust > 6.2831853f) gust -= 6.2831853f;
    humPhase += 50.0f/RATE; if (humPhase >= 1) humPhase -= 1;
    float tri = humPhase < .5f ? humPhase*4 - 1 : 3 - humPhase*4;
    float amb = (windLow - windSlow)*(.09f + .05f*sinf(gust)) + tri*110;
    for (int c = 0; c < 2; c++) {
      float x = mix[f*2+c]*.8f + (c ? b : a)*.6f + amb;
      x = x*master*1.2f; x = x/(1 + fabsf(x)/70000.0f);   /* soft limit, like an overloaded body camera microphone */
      out[f*2+c] = x > 32767 ? 32767 : x < -32768 ? -32768 : (short)x;
    }
  }
}

#ifdef __vita__
static int mixer(SceSize args, void *argp) {
  static short buf[2][GRAIN*2]; int which = 0;
  int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, GRAIN, RATE, SCE_AUDIO_OUT_MODE_STEREO);
  if (port < 0) return 0;
  for (;;) { audio_mix(buf[which], GRAIN); sceAudioOutOutput(port, buf[which]); which ^= 1; }
  return 0;
}
void audio_init(const short *pcm) {
  data = pcm; lock = sceKernelCreateMutex("mix", 0, 0, NULL);
  SceUID t = sceKernelCreateThread("mixer", mixer, 0x10000100, 0x10000, 0, 0, NULL);
  if (t >= 0) sceKernelStartThread(t, 0, NULL);
}
#else
void audio_init(const short *pcm) { data = pcm; }
#endif
