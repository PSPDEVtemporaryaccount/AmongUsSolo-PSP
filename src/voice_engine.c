#include <pspaudio.h>
#include <stddef.h>
#include "voice_engine.h"

#define VOICE_RATE 11025
#define VOICE_SAMPLES 2048

static short __attribute__((aligned(64))) voice_samples[VOICE_SAMPLES];
static int voice_ready = 0;

int psp_voice_init(void)
{
    int result;
    if (voice_ready) return 0;
    result = sceAudioInputInit(0, 0x8000, 0);
    if (result < 0) return result;
    voice_ready = 1;
    return 0;
}

/* Captures about 186 ms of microphone audio and returns a 0..100 level. */
int psp_voice_capture_level(int *level)
{
    unsigned long long energy = 0;
    int i, peak = 0;
    int result;
    if (!level || !voice_ready) return -1;

    result = sceAudioInputBlocking(VOICE_SAMPLES, VOICE_RATE, voice_samples);
    if (result < 0) return result;

    for (i = 0; i < VOICE_SAMPLES; ++i) {
        int sample = voice_samples[i];
        int magnitude = sample < 0 ? -sample : sample;
        if (magnitude > peak) peak = magnitude;
        energy += (unsigned long long)(sample * sample);
    }

    /* RMS normalized to the signed 16-bit PCM range. */
    {
        unsigned int mean = (unsigned int)(energy / VOICE_SAMPLES);
        unsigned int root = 0;
        unsigned int bit = 1u << 30;
        while (bit > mean) bit >>= 2;
        while (bit) {
            if (mean >= root + bit) {
                mean -= root + bit;
                root = (root >> 1) + bit;
            } else {
                root >>= 1;
            }
            bit >>= 2;
        }
        *level = (int)((root * 100u) / 32768u);
    }
    if (*level > 100) *level = 100;
    (void)peak;
    return 0;
}

void psp_voice_shutdown(void)
{
    /* The PSP audio input module is system-managed; no output channel to free. */
    voice_ready = 0;
}
