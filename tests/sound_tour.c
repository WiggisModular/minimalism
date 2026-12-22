/* SPDX-License-Identifier: GPL-3.0-only */
/* Every sound of inc_voice.h on a computer: the 26 instruments (an arpeggio each, in its register), the pulse, the
 * drums one by one -> a WAV to listen to, and each sound's peak and loudness, so no instrument stands out or clips.
 * With "perf": the worst case, all 18 voices on the dearest sound, timed per frame (run it on the old engine too:
 * tests/run_tests.sh does, the new one must not cost much more).
 *
 *   cc -O2 -Ifirmware/src -o build/host/sound_tour tests/sound_tour.c && build/host/sound_tour build/host/sounds.wav
 *   build/host/sound_tour perf */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "inc_voice.h"

#define FS 44100u
#define NSND (sizeof INC_SND / sizeof INC_SND[0])
#define PEAK_MAX 9000                           /* one voice at velocity 110, mixer 26000: the kicks' peak (~8950) */
#ifndef TOUR_NAMES                              /* (the old engine has no names for its drums) */
#define TOUR_NAMES 1
#endif

static int16_t *wav;
static uint32_t wav_n, wav_cap;
static double rms_acc;
static int32_t peak;
static uint32_t rms_n;

static void render(uint32_t frames)
{
    static int32_t blk[2u * 256u];
    while (frames) {
        uint32_t n = frames < 256u ? frames : 256u, i;
        memset(blk, 0, sizeof blk);
        iv_render(blk, n);
        if (wav_n + n > wav_cap) { wav_cap = (wav_n + n) * 2u; wav = realloc(wav, wav_cap * 4u); }
        for (i = 0; i < 2u * n; i++) {
            int32_t x = blk[i], a = x < 0 ? -x : x, y = x * 4;   /* (the WAV 12 dB up: one voice is a quarter of the
                                                 * scale, the 17 share it) */
            if (a > peak) peak = a;
            rms_acc += (double)x * x; rms_n++;
            wav[2u * wav_n + i] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
        }
        wav_n += n;
        frames -= n;
    }
}
static uint32_t ms(uint32_t m) { return m * FS / 1000u; }

static void write_wav(const char *path)
{
    FILE *f = fopen(path, "wb");
    uint32_t bytes = wav_n * 4u, v;
    if (!f) { perror(path); exit(1); }
    fwrite("RIFF", 1, 4, f); v = 36u + bytes; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f);
    { uint16_t h[2] = {1, 2}; fwrite(h, 2, 2, f); }
    v = FS; fwrite(&v, 4, 1, f); v = FS * 4u; fwrite(&v, 4, 1, f);
    { uint16_t h[2] = {4, 16}; fwrite(h, 2, 2, f); }
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f); fwrite(wav, 4, wav_n, f);
    fclose(f);
}

static double perf(void)                        /* ns per frame, the dearest sound on every voice */
{
    double worst = 0;
    uint32_t s, v, rep;
    static int32_t blk[2u * 256u];
    for (s = 0; s < NSND; s++) {
        clock_t t0;
        double ns;
        for (v = 0; v < IV_N; v++) iv_note(v, s, 48u + v, 110);
        t0 = clock();
        for (rep = 0; rep < 2000u; rep++) {     /* ~11.6 s of sound; the notes held on (a sustain) */
            memset(blk, 0, sizeof blk);
            iv_render(blk, 256u);
            if (rep % 50u == 0u) for (v = 0; v < IV_N; v++) iv_note(v, s, 48u + v, 110);   /* (no decay to silence) */
        }
        ns = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / (2000.0 * 256.0);
        if (ns > worst) worst = ns;
        for (v = 0; v < IV_N; v++) { iv_off(v); }
        for (rep = 0; rep < 400u; rep++) { memset(blk, 0, sizeof blk); iv_render(blk, 256u); }
    }
    return worst;
}

int main(int argc, char **argv)
{
    uint32_t s, k, fails = 0;
    double ref = 0;
    iv_init();
    if (argc > 1 && !strcmp(argv[1], "perf")) {
        printf("perf %.1f ns a frame (18 voices on the dearest sound)\n", perf());
        return 0;
    }
    for (s = 0; s < NSND; s++) {
        int32_t base = 60;
        uint32_t drum = INC_SND[s].fixed_inc != 0u;
        double r;
        rms_acc = 0; rms_n = 0; peak = 0;
        if (s < INC_NMELODIC) base += 12 * INC_SND[s].oct;
        if (drum) { iv_note(0, s, 60, 110); render(ms(350)); iv_off(0); render(ms(150)); }
        else {
            static const int8_t ARP[5] = {0, 4, 7, 12, 7};
            for (k = 0; k < 5u; k++) { iv_note(0, s, (uint32_t)(base + ARP[k]), 100); render(ms(k == 4u ? 700 : 220)); iv_off(0); render(ms(k == 4u ? 300 : 30)); }
        }
        r = sqrt(rms_acc / (rms_n ? rms_n : 1u));
        if (s == 0u) ref = r;
        render(ms(150));                        /* (a gap) */
        printf("%2u %-12s peak %6d  rms %7.1f  %+5.1f dB\n", s,
               s < INC_NINSTR && s < INC_NMELODIC ? INC_INSTR_NAME[s] : s == INC_SND_PULSE ? "PULSE" : "drum",
               peak, r, 20.0 * log10(r / ref));
        if (peak > PEAK_MAX) { printf("   ^ louder than the kicks (%d)\n", PEAK_MAX); fails++; }
    }
    write_wav(argc > 1 ? argv[1] : "build/host/sounds.wav");
    printf("sound -> %s (%.1f s)\n", argc > 1 ? argv[1] : "build/host/sounds.wav", wav_n / (double)FS);
    return fails != 0;
}
