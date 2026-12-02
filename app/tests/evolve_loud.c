/* SPDX-License-Identifier: GPL-3.0-only */
/* US-87: each sound's loudness, for EVOLVE's sound profiles (tools/gen_evolve_prof.py writes firmware/src/evolve_prof.h
 * from it; tests/evolve_test.c measures a few again, so a table older than the sounds is caught). One note at velocity
 * 100, channel level 100, centre: C2 for a bass, C4 else, held 0.6 s, measured over 1 s (its release included); a kit:
 * kick, snare, hat a quarter apart. Prints "id|engine|preset|category|attack|release|oneshot|dB" a line. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "synth.c"

static double ev_loud_db(uint32_t id)
{
    int32_t out[2 * CTL];
    uint32_t b, i, blocks = 44100u / CTL, kit = sounds[id].e->oneshot, c = cat_of(id);
    double sum = 0;
    synth_init();
    synth_role(0, kit ? ROLE_DRUMS : c == CAT_BASS ? ROLE_BASS : ROLE_LEAD);
    synth_sound(0, id);
    synth_level(0, 100, 64);
    for (b = 0; b < blocks; b++) {
        uint32_t t = b * CTL;
        if (kit) {
            if (t / 11025u != (t + CTL) / 11025u || !b) {
                static const uint8_t K[3] = {36, 38, 42};
                uint32_t k = b ? (t + CTL) / 11025u : 0u;
                if (k < 3u) synth_on(0, K[k], 100);
            }
        } else if (!b) synth_on(0, c == CAT_BASS ? 36u : 60u, 100);
        else if (!kit && t <= 26460u && t + CTL > 26460u) synth_off(0, c == CAT_BASS ? 36u : 60u);
        memset(out, 0, sizeof out);
        synth_apply();
        synth_render(out, CTL);
        for (i = 0; i < 2 * CTL; i++) sum += (double)out[i] * out[i];
    }
    sum /= (double)blocks * CTL * 2.0;
    return sum > 0 ? 10.0 * log10(sum / (32768.0 * 32768.0)) : -120.0;
}

#ifndef EV_LOUD_NOMAIN
int main(void)
{
    uint32_t i;
    synth_init();
    for (i = 0; i < sound_count; i++) {
        uint32_t n = sound_count, c;
        double db = ev_loud_db(i);
        synth_init();
        c = cat_of(i);
        printf("%u|%s|%s|%s|%u|%u|%d|%.2f\n", i, sounds[i].e->name, sounds[i].pr->name, c < CAT_N ? CAT_NAME[c] : "?",
               (unsigned)sounds[i].pr->env[0], (unsigned)sounds[i].pr->env[3], sounds[i].e->oneshot ? 1 : 0, db);
        (void)n;
    }
    return 0;
}
#endif
