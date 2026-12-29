/* Sound mixer: the browser game's synthesised sounds, with distance, stereo, muffling through walls and echo. */
#ifndef AUDIO_H
#define AUDIO_H
#define RATE 22050
void audio_init(const short *pcm);                            /* starts the mixer thread on the Vita */
void audio_play(int id, float vol, float rate, float pan, int muffled, float wait);
void audio_volume(float v);
void audio_mix(short *out, int frames);                       /* stereo, interleaved */
#endif
