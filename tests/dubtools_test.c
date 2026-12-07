/* SPDX-License-Identifier: GPL-3.0-only OR MIT
 * Copyright (C) 2026 cursedsound
 * (cursed-os 0.21.0, GG: "check out this repo [DUB-1] and look what we could do to make our firmware better" - "do 1,
 * 2, 3, and 5", "also the ui is too menu divy and too cluttered") With the audio and the main loop running:
 *   THROW    FX + black 1..6: that track's delay send lifted and the throw tail on while held, nothing after;
 *   SIREN    FX + black 10 / 11: a siren and a laser out of a silent mix; a tap plays a bar;
 *   BLUR     DELAY 3's BLUR: 0 the same echo run after run, up it smears the repeats;
 *   GLIDE    the RAMP source rises across GLIDE BAR's span and starts again; WANDR moves slowly, each track its own;
 *   VARIANT  a fill by itself on the bar before every 4th (8th); OFF: none;
 *   LOCK     HOME + black 10: LOCK GEN on / off, kept in the settings;
 *   SETUP    GLO held: the SETUP list (white 3: STAGE), SELECT through it; a tap: MIX COMP LIMIT round; GLO + OCT+ the
 *            HINTS;
 *   READER   the FM-1 Screen Reader (announce.c): silent until HELLO; then the page, a knob once it rests, a message.
 *   cc -O1 -w -DCOS_SLIM=1 -Ibuild/gen -Ifirmware/src -Itests -o build/t/dubtools_test tests/dubtools_test.c -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
static char said[64][160];                              /* the reader's SAYs, as sent */
static int nsaid, nsent;
static int ann_wire_send(const uint8_t *p, uint32_t n)
{
    nsent++;
    if (n > 7u && p[4] == 16u && nsaid < 64) {          /* F0 7D 53 52 16 flags text.. F7 */
        uint32_t i, o = 0;
        for (i = 6; i + 1u < n && o < 159u; i++) said[nsaid][o++] = (char)p[i];
        said[nsaid][o] = 0;
        nsaid++;
    }
    return 0;
}
#define ANN_NAME "cursed os"
#define ANN_MAX 120u
#include "../firmware/src/announce.c"
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); } else printf("ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static void frame16(void) { host_ticks += 16000u; fm1_ms += 16u; ui_input(); ui_draw(); }
static double blk_e;                                    /* the blocks' energy since it was zeroed */
static int32_t blk_o[2u * CTL];
static void blk(void)
{
    static uint32_t acc;
    uint32_t i;
    song.master_q12 = 4096;                             /* (mix_block runs events_block itself) */
    mix_block(blk_o, CTL);
    for (i = 0; i < 2u * CTL; i++) blk_e += (double)blk_o[i] * blk_o[i];
    acc += CTL;
    if (acc >= FS / 60u) { acc -= FS / 60u; fm1_ms += 16u; host_ticks += 16000u; song_poll(); ui_input(); }
}
static void blocks(uint32_t n) { while (n--) blk(); }
static void play_from_top(void) { transport_req = 2; blk(); blk(); transport_req = 1; blk(); blk(); }
static void all_mute(int m) { uint32_t k; for (k = 0; k < NTRK; k++) trk[k].p[P_MUTE] = (int16_t)m; }
static void btn(uint32_t b, int down)
{
    if (down) { fm1_in.buttons |= 1u << panel.btn[b]; host_pressed |= 1u << panel.btn[b]; }
    else { fm1_in.buttons &= ~(1u << panel.btn[b]); host_released |= 1u << panel.btn[b]; }
    frame16();
}
static void key(uint32_t k, int down)
{
    if (down) { fm1_in.notes |= 1u << k; host_notes |= 1u << k; }
    else fm1_in.notes &= ~(1u << k);
    frame16();
}

static void throws(void)
{
    uint32_t k;
    play_from_top();
    cfx_held = CX_BIT(CX_T1 + 2);                       /* black 3: THROW T3 */
    blocks(8);
    CHECK(hthr == 4u && trk_throw[2] > 100 && cx.tt, "THROW T3 held: track 3's send lifted (%u), the throw's tail on",
          trk_throw[2]);
    for (k = 0; k < NTRK; k++) if (k != 2u) trk_throw[k] = 0;
    blocks(4);
    CHECK(!trk_throw[0] && !trk_throw[5], "only track 3's");
    cfx_held = 0;
    blocks(FS / CTL);                                   /* a second on */
    CHECK(hthr == 0u && trk_throw[2] < 100, "let go: no throw held (send %u, falling)", trk_throw[2]);
    CHECK(CFX_B[0] == CX_CODE + CX_T1 && CFX_B[5] == CX_CODE + CX_T1 + 5 && CFX_B[9] == CX_CODE + CX_SIR &&
          CFX_B[10] == CX_CODE + CX_LAS, "the pad: black 1..6 THROW T1..T6, 10 SIREN, 11 LASER");
    seq_stop(); blk();
}

static void sirens(void)
{
    double e0, e1, e2;
    uint32_t b;
    seq_stop(); all_mute(1);
    blocks(2u * FS / CTL);
    blk_e = 0; blocks(64); e0 = blk_e;
    cfx_held = CX_BIT(CX_SIR);
    blocks(16); blk_e = 0; blocks(64); e1 = blk_e;
    CHECK(e1 > 1e9 && e1 > e0 * 100.0, "SIREN held: heard out of silence (%.3g against %.3g)", e1, e0);
    cfx_held = 0;
    blocks(FS / CTL / 2);
    cfx_held = CX_BIT(CX_LAS);
    blocks(16); blk_e = 0; blocks(64); e2 = blk_e;
    CHECK(e2 > 1e9, "LASER held: heard (%.3g)", e2);
    cfx_held = 0;
    cx.sr[0] = cx.sr[1] = 0;
    blocks(4u * FS / CTL);                              /* (the echo of it rings out too) */
    blk_e = 0; blocks(64);
    CHECK(blk_e < e1 / 30.0, "let go: gone (%.3g)", blk_e);
    cfx_press(CX_CODE + CX_SIR, 1); cfx_press(CX_CODE + CX_SIR, 0);   /* a tap: a bar */
    b = 16u * div_samples(2);
    blocks(b / CTL / 2); blk_e = 0; blocks(32);
    CHECK(blk_e > 1e9, "SIREN tapped: still going half a bar on (%.3g)", blk_e);
    all_mute(0);
}

static uint64_t echo_sig(int32_t blur)
{
    uint64_t h = 1469598103934665603ull;
    uint32_t i, j;
    seq_stop(); cfx_held = 0; cx.sr[0] = cx.sr[1] = 0;
    song.g[G_DFDBK] = 0; song.g[G_DBLUR] = 0;
    blocks(6u * FS / CTL);                              /* (the line empties) */
    memset(cx.sph, 0, sizeof cx.sph); memset(cx.sl, 0, sizeof cx.sl); memset(cx.slp, 0, sizeof cx.slp);
    memset(cx.sg, 0, sizeof cx.sg);
    song.g[G_DBLUR] = (int16_t)blur;
    song.g[G_DMIX] = 60; song.g[G_DFDBK] = 70;
    for (i = 0; i < NTRK; i++) trk[i].p[P_DLY] = 80;
    play_from_top();
    for (i = 0; i < 600u; i++) {
        cfx_held = i < 60u ? CX_BIT(CX_SIR) : 0u;      /* (a siren into the delay, then its echoes alone) */
        blk();
        if (i >= 300u) for (j = 0; j < 2u * CTL; j += 7u) h = (h ^ (uint32_t)(blk_o[j] >> 4)) * 1099511628211ull;
    }
    return h;
}
static void blur(void)
{
    int32_t z;
    echo_sig(0);
    z = fx.bl_lp | fx.bl_x[0] | fx.bl_y[3];
    CHECK(!z, "BLUR 0: its filters never run (the echo exactly as before 0.21.0)");
    echo_sig(80);
    CHECK(fx.bl_lp != 0 && fx.bl_y[3] != 0, "BLUR 80: the repeats go through it (smeared, darker)");
    CHECK(str_eq(GP[G_DBLUR].label, "BLUR") && GP[G_DBLUR].min == 0 && GP[G_DBLUR].max == 100,
          "BLUR: 0 .. 100");
    song.g[G_DBLUR] = 0; cfx_held = 0;
    seq_stop(); blk();
}

static void glide(void)
{
    uint32_t span, i;
    int32_t r0, r1, w0, w1, x0;
    favorites.factory[8][17] = cos_lv2 = 0;             /* GLIDE BAR 16 */
    span = 16u * 16u * div_samples(2);
    play_from_top();
    r0 = gl_ramp;
    blocks(span / 2u / CTL);
    r1 = gl_ramp;
    CHECK(r0 < 1000 && r1 > 14000 && r1 < 19000, "RAMP: 0 at PLAY, half way after 8 bars (%d, %d)", r0, r1);
    blocks(span / 2u / CTL + 8u);
    CHECK(gl_ramp < 3000, "after 16 bars: from 0 again (%d)", gl_ramp);
    CHECK(mod_tsrc(&trk[0], MS_RAMP, 0) == gl_ramp, "the matrix's RAMP source: it");
    w0 = mod_tsrc(&trk[0], MS_WANDER, 0); x0 = mod_tsrc(&trk[1], MS_WANDER, 0);
    for (i = 0; i < 6u; i++) blocks(span / 8u / CTL);
    w1 = mod_tsrc(&trk[0], MS_WANDER, 0);
    CHECK(w0 != w1 && w0 != x0, "WANDR: moves over the span, each track its own (%d %d, %d)", w0, w1, x0);
    CHECK(str_eq(N_MSRC[MS_RAMP], "RAMP") && str_eq(N_MSRC[MS_WANDER], "WANDR"), "their names in the matrix");
    seq_stop(); blk();
}

static void variant(void)
{
    uint32_t v, fills, was, bar_of[8], i;
    for (v = 0; v < 3u; v++) {
        fills = 0; was = 0;
        favorites.factory[8][17] = cos_lv2 = (uint8_t)(v << 2);
        play_from_top();
        for (i = 0; i < beat_samples() * 4u * 16u / CTL; i++) {
            blk();
            if (fill_on && !was && fills < 8u) bar_of[fills++] = bar_n;
            was = fill_on;
        }
        seq_stop(); blk(); blk();
        if (!v) CHECK(fills == 0u, "VARIANT OFF: no fill by itself in 16 bars");
        if (v == 1u) CHECK(fills >= 3u && fills <= 4u && (bar_of[0] & 3u) == 3u && (bar_of[1] & 3u) == 3u,
                           "VARIANT 4: a fill on the bar before every 4th (%u fills, bars %u %u)", fills, bar_of[0], bar_of[1]);
        if (v == 2u) CHECK(fills >= 1u && fills <= 2u && (bar_of[0] & 7u) == 7u, "VARIANT 8: every 8th (%u, bar %u)",
                           fills, bar_of[0]);
    }
    favorites.factory[8][17] = cos_lv2 = 0;
}

static void lock(void)
{
    cz.idle_up = 0; cz.idle_eat = 0; cz.act_ms = fm1_ms;  /* (16 bars untouched: the IDLE screen; awake) */
    cz.mode = CM_HOME; frame16();
    cos_lv2 = 0;
    btn(B_HOME, 1); key(BK[9], 1); key(BK[9], 0); btn(B_HOME, 0);
    CHECK(gen_lock && favorites.factory[8][17] == cos_lv2, "HOME + black 10: LOCK GEN on, in the settings");
    btn(B_HOME, 1); key(BK[9], 1); key(BK[9], 0); btn(B_HOME, 0);
    CHECK(!gen_lock, "again: off");
}

static void setup(void)
{
    const cpg_t *p;
    uint32_t n, i, both = 0;
    cos_pages(CM_MIX, &p, &n);
    CHECK(str_eq(p[CZ_SETUP[0]].tab, "SYNTAKT") && str_eq(p[CZ_SETUP[3]].tab, "STAGE 2") &&
          str_eq(p[CZ_SETUP[4]].tab, "MIDI") && str_eq(p[CZ_SETUP[9]].tab, "SYSTEM"), "the SETUP list: GLO's pages");
    for (i = 0; i < n; i++) {
        uint32_t k, setup = 0;
        for (k = 0; k < sizeof CZ_SETUP; k++) setup |= CZ_SETUP[k] == i;
        both += setup && cos_ess(CM_MIX, p, i, n);
    }
    CHECK(!both, "no page both everyday and setup");
    cz.mode = CM_HOME; frame16();
    btn(B_GLO, 1);
    for (i = 0; i < 20u; i++) frame16();
    CHECK(cos_setup_up() && cz.mode == CM_HOME, "GLO held: the SETUP list up, the page under it kept");
    key(WK[2], 1); key(WK[2], 0);
    CHECK(cz.mode == CM_MIX && str_eq(cos_page()->tab, "STAGE"), "white 3: STAGE (%s)", cos_page()->tab);
    host_enc[panel.enc[EN_SELECT]] += panel.dir[EN_SELECT]; frame16();
    CHECK(str_eq(cos_page()->tab, "STAGE 2"), "SELECT: the next one (%s)", cos_page()->tab);
    btn(B_GLO, 0);
    CHECK(cz.mode == CM_MIX && str_eq(cos_page()->tab, "STAGE 2") && cos_setup_at() == 3, "let go: there");
    btn(B_GLO, 1); btn(B_GLO, 0);
    CHECK(cos_setup_at() < 0 && cos_ess(CM_MIX, p, cz.tab[CM_MIX] % n, n), "a GLO tap from a setup page: an everyday one (%s)",
          cos_page()->tab);
    {
        uint32_t seen = 0;
        for (i = 0; i < 6u; i++) {
            const char *t = cos_page()->tab;
            seen |= str_eq(t, "MIX") ? 1u : str_eq(t, "COMP") ? 2u : str_eq(t, "LIMIT") ? 4u : 8u;
            btn(B_GLO, 1); btn(B_GLO, 0);
        }
        CHECK(seen == 7u, "GLO's taps: MIX, COMP, LIMIT round, nothing else (%x)", seen);
    }
    cos_lv2 = 0;
    btn(B_GLO, 1); btn(B_OCTUP, 1); btn(B_OCTUP, 0); btn(B_GLO, 0);
    CHECK(COS_HINTS && favorites.factory[8][17] == cos_lv2, "GLO + OCT+: HINTS on, kept");
    CHECK(cz.mode == CM_MIX && cos_setup_at() < 0, "and no page change for it");
    btn(B_GLO, 1); btn(B_OCTUP, 1); btn(B_OCTUP, 0); btn(B_GLO, 0);
    CHECK(!COS_HINTS, "again: off (calm, the default)");
}

static void reader(void)
{
    static const uint8_t HELLO[] = {0x7D, 0x53, 0x52, 1, 1}, BYE[] = {0x7D, 0x53, 0x52, 2};
    int s0;
    uint32_t i;
    cz.mode = CM_HOME; cz.tab[CM_HOME] = 0; frame16(); frame16();
    nsent = nsaid = 0;
    for (i = 0; i < 10u; i++) frame16();
    cos_say("SAVED");
    CHECK(nsent == 0, "no reader: nothing sent (%d)", nsent);
    CHECK(ann_frame(HELLO, sizeof HELLO, fm1_ms) == 1 && ann_on(), "HELLO: a reader listens");
    frame16(); frame16();
    CHECK(nsaid >= 1 && strstr(said[nsaid - 1], "HOME PERFORM") && strstr(said[nsaid - 1], "BPM"),
          "the screen at once: \"%s\"", nsaid ? said[nsaid - 1] : "");
    s0 = nsaid;
    cz.mode = CM_FX; cz.tab[CM_FX] = 0; frame16(); frame16();
    CHECK(nsaid > s0 && strstr(said[nsaid - 1], "FX SEND"), "a page opened: said (\"%s\")", nsaid ? said[nsaid - 1] : "");
    s0 = nsaid;
    host_enc[panel.enc[EN_K1]] += 3; frame16();
    CHECK(nsaid == s0, "a knob turning: not yet");
    for (i = 0; i < 16u; i++) frame16();
    CHECK(nsaid == s0 + 1 && strstr(said[nsaid - 1], "DIST"), "at rest: its name and value (\"%s\")", nsaid ? said[nsaid - 1] : "");
    s0 = nsaid;
    cos_say("SAVED");
    CHECK(nsaid == s0 + 1 && str_eq(said[nsaid - 1], "SAVED"), "a message: said");
    ann_frame(BYE, sizeof BYE, fm1_ms);
    s0 = nsaid; cos_say("SAVED"); frame16();
    CHECK(nsaid == s0 && !ann_on(), "BYE: quiet again");
}

int main(void)
{
    ui_power_on(); load_depth++; fm6_init(); power_on_parts(); load_depth--;
    cz.flip = 1;
    frame16();
    throws();
    sirens();
    blur();
    glide();
    variant();
    lock();
    setup();
    reader();
    printf(fails ? "dubtools: %d FAILED\n" : "dubtools: all ok\n", fails);
    return fails != 0;
}
