// SPDX-License-Identifier: GPL-3.0-only
// The Vibe's chopper (vibe/minimalism/chop.h) on the computer, for tests/chop_test.mjs:
//   chop_host file.mid voice gridIndex mode transpose chords   -> the voices, the bar, the tempo and the fragments as JSON
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#define INC_SOUND(p, note, vel) ((void)(p), (void)(note), (void)(vel))
#include "../firmware/src/inc_engine.h"
#include "../vibe/minimalism/chop.h"

int main(int argc, char **argv)
{
    static uint8_t d[1 << 20];
    static inc_ufrag_t u;
    FILE *f;
    uint32_t n, i, k;
    int v;
    if (argc != 7 || !(f = fopen(argv[1], "rb"))) return 2;
    n = (uint32_t)fread(d, 1, sizeof d, f);
    fclose(f);
    if (ch_scan(d, n)) { puts("{\"error\":true}"); return 0; }
    printf("{\"bar\":%u,\"bpm\":%u,\"voices\":[", ch_bar, ch_bpm);
    for (v = 0; v < ch_nvoice; v++)
        printf("%s[\"%u:%u\",%u,%u,%u]", v ? "," : "", ch_voice[v].track, ch_voice[v].ch, ch_voice[v].count, ch_voice[v].lo, ch_voice[v].hi);
    v = atoi(argv[2]);
    ch_read(d, n, v, CH_GRID[atoi(argv[3])], atoi(argv[5]), atoi(argv[6]));
    ch_auto(atoi(argv[4]));
    ch_fragments();
    printf("],\"total\":%u,\"frags\":[", ch_total);
    for (i = 0; i < ch_nfrag; i++) {
        ch_get(i, &u);
        printf("%s[%u,%u,[", i ? "," : "", ch_frag[i].at, u.len);
        for (k = 0; k < u.n; k++) printf("%s[%u,%u,%u,%u]", k ? "," : "", u.ev[k].note, u.ev[k].vel, u.ev[k].start, u.ev[k].dur);
        printf("]]");
    }
    printf("]}\n");
    return 0;
}
