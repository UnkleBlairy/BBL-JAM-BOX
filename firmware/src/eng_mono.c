/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Blair (blairysbeatlab), BBL JAM BOX */
/* MONO: one analog-style voice in the vein of a Minimoog (not a copy of one). Two oscillators, a square sub, a drive
 * before the filter; the filter, its envelope and the ENV are DIGITAL's pages (FILTER / FILTER ENV / ENV).
 *   OSC 1: WAVE  the two oscillators' waves (SAW SQR TRI SIN in pairs, then each doubled), MIX  osc 1 .. osc 2,
 *          FINE  osc 2 -1 .. +1 semitone (centre: in tune), SEMI  osc 2 0 .. +24 semitones
 *   OSC 2: SUB  -1 / -2 / -3 octaves (a square), SUBVL  its level, PW  osc 1's shape (SQR: the pulse width,
 *          TRI: a wavefold, SIN: fewer and fewer levels to a square, SAW: a hidden oscillator it is hard synced to,
 *          1x .. 8x the note), SAT (P_LN0)  drive into a soft clip before the filter
 *   FILTER: its own (mono_filter): CUT RES, TYPE (P_LN1 on the FILTER page, params.c page_id_an) a blend LP .. BP .. HP,
 *          the filter envelope's AMT; RES from the top quarter rings, squeals and whistles on its own (MS-20-like)
 * Band-limited (polyBLEP) saws, pulses, sync. One voice (.poly 1); every press retriggers both envelopes (V_MONO).
 * The voice's state: ph[0] osc 1, ph[1] osc 2, ph[2] the sub; s[0..1] the filter, s[2..3] its envelope (as SAMPLER's),
 * s[4..5] osc 1 / 2's sync partner, s[6..7] their sync jump (the sample before the reset to the one after it). */
#define MONO_NW 10u
static const char *const N_MWAVE[MONO_NW] = {"SW+SQ", "SW+TR", "SW+SN", "SQ+TR", "SQ+SN", "TR+SN",
                                             "SW+SW", "SQ+SQ", "TR+TR", "SN+SN"};
enum { MW_SAW, MW_SQR, MW_TRI, MW_SIN };
static const uint8_t MONO_W[MONO_NW][2] = {{MW_SAW, MW_SQR}, {MW_SAW, MW_TRI}, {MW_SAW, MW_SIN}, {MW_SQR, MW_TRI},
                                          {MW_SQR, MW_SIN}, {MW_TRI, MW_SIN}, {MW_SAW, MW_SAW}, {MW_SQR, MW_SQR},
                                          {MW_TRI, MW_TRI}, {MW_SIN, MW_SIN}};
static const char *const N_MSUB[3] = {"-1", "-2", "-3"};
static const char *const N_MMACH[1] = {"MONO"};
static const param_desc_t MONO_SAT = {"SAT", F_INT, 0, 127, 0, 0, 0};   /* P_LN0 on a MONO track (params.c track_desc) */
static const param_desc_t MONO_TYPE = {"TYPE", F_INT, 0, 127, 0, 0, 0};  /* P_LN1: 0 LP, 64 BP, 127 HP, blended between */

/* the filter: eng_digital.c mono_filter (FM SYN's too) */

/* osc 2's tuning: Q16 ratio to osc 1 for d 1/64 semitones (0 .. +24 semitones + -1 .. +1) */
static uint32_t mono_ratio(int32_t d)
{
    uint32_t base = pitch_inc(60u * 16u), a, b, x;
    int32_t p = 60 * 16 * 4 + d;
    a = pitch_inc((uint32_t)(p >> 2));
    b = pitch_inc((uint32_t)(p >> 2) + 1u);
    x = a + (uint32_t)(((uint64_t)(b - a) * (uint32_t)(p & 3)) >> 2);
    return (uint32_t)(((uint64_t)x << 16) / base);
}

/* one oscillator's sample: wave w at phase *ph (advanced by inc), pw 0..127 << 8 its shape (Q8: smooth.c); *sp, *jp its sync partner and
 * jump (SAW) */
/* a / b with a quotient that fits 32 bits (hard sync's; the compiler's own 64-bit divide lives in the flash) */
static AUDIO_RAM uint32_t mono_div64(uint64_t a, uint32_t b)
{
#ifdef FELUCCA_WEB
    return (uint32_t)(a / b);
#else
    uint32_t hi = (uint32_t)(a >> 32), lo = (uint32_t)a, q = 0, i;
    for (i = 0; i < 32u; i++) {
        uint32_t top = hi >> 31;
        hi = (hi << 1) | (lo >> 31);
        lo <<= 1;
        q <<= 1;
        if (top || hi >= b) {
            hi -= b;
            q |= 1u;
        }
    }
    return q;
#endif
}

static inline __attribute__((always_inline)) int32_t mono_osc(uint32_t w, uint32_t *ph, uint32_t inc, uint32_t pw, int32_t *sp, int32_t *jp)
{
    uint32_t p = *ph, y;
    int32_t o;
    switch (w) {
    case MW_SAW:
        if (!pw) {
            o = osc_saw(p, inc);
            break;
        }
        {                                               /* hard sync: the partner at 1x .. 8x, reset as osc wraps */
            uint32_t si = (uint32_t)(((uint64_t)inc * (65536u + pw * 1792u / 127u)) >> 16), s = (uint32_t)*sp;   /* (pw Q8) */
            if (p > 0xFFFFFFFFu - inc) {               /* the wrap comes next sample: the partner's jump at it */
                uint32_t at = s + mono_div64((uint64_t)si * (0xFFFFFFFFu - p), inc);
                *jp = -(int32_t)(at >> 16);             /* (from its value there down to the reset's -32768) */
            }
            o = ((int32_t)(s >> 16) - 32768) - blep(s, si);
            if (p < inc || p > 0xFFFFFFFFu - inc)      /* the reset's own step, band-limited */
                o += (blep(p, inc) * *jp) >> 16;
            s += si;
            if (p + inc < p)                           /* osc wraps: the partner starts again where it would be */
                s = mono_div64((uint64_t)si * (p + inc), inc);
            *sp = (int32_t)s;
        }
        break;
    case MW_SQR:                                        /* PW: 50 % .. 5 % */
        o = osc_pulse(p, inc, 0x80000000u - pw * (0x73333333u / 127u / 256u));   /* (pw Q8) */
        break;
    case MW_TRI:                                        /* PW: folded back into range, more and more */
        o = osc_tri(p);
        if (pw) {
            o = (o * (int32_t)((32512u + pw * 3u) >> 4)) / 2032;   /* x1 .. x4 (pw Q8) */
            while (o > 32767 || o < -32768)
                o = o > 32767 ? 65534 - o : -65536 - o;
        }
        break;
    default:                                            /* MW_SIN, PW: 16 bits .. 1 (a square) */
        o = osc_sine(p);
        if (pw) {
            uint32_t sh = 1u + pw * 14u / (127u << 8), q = 1u << sh;    /* (a level every q: 2 .. 32768; pw Q8) */
            y = (uint32_t)(o + 32768);
            o = (int32_t)((y >> sh << sh) + (q >> 1)) - 32768;
            o = clamp(o, -32767, 32767);
        }
        break;
    }
    *ph = p + inc;
    return o;
}

static void mono_note_on(track_t *t, voice_t *v)
{
    const int16_t *p = t->p;
    v->s[2] = !p[P_FE_ATK] ? 1 << 24 : v->env ? v->s[2] : 0;   /* the filter envelope: a retrigger's from where it is */
    v->s[3] = p[P_FE_ATK] ? 1 : 2;
}

static int32_t mono_cs[NTRK];                           /* each track's CUT as it glides to the knob (+1; 0: not yet) */

static AUDIO_RAM void mono_run(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m, uint32_t ratio)
{
    const int16_t *p = t->p;
    uint32_t i, wv = (uint32_t)p[P_E0] % MONO_NW, w1 = MONO_W[wv][0], w2 = MONO_W[wv][1];
    uint32_t sub = (uint32_t)p[P_E4] % 3u, pw = (uint32_t)clamp(smq(t, SK_E6), 0, 127 << 8);   /* (smooth.c: Q8) */
    int32_t mixq = clamp(smq(t, SK_E1), 0, 127 << 8) * 64 / 127, sublv = clamp(smq(t, SK_E5), 0, 127 << 8);   /* (MIX Q14) */
    int32_t sat = clamp(smq(t, SK_LN0), 0, 127 << 8);
    uint32_t inc1 = m->inc, inc2, incs;
    int32_t drv = 32768 + ((sat * sat) >> 14);          /* SAT: x1 .. ~x2 squared, so the top screams (Q15) */
    inc2 = (uint32_t)(((uint64_t)inc1 * ratio) >> 16);   /* FINE -64..63: +-1 st */
    incs = inc1 >> (sub + 1u);
    /* the filter, with DIGITAL's envelope and DRIVE. CUT and its LFOs glide (~20 ms: a knob's steps are no jumps), the
     * key tracking and the envelope don't (a pluck keeps its snap) */
    int32_t *cs = &mono_cs[(uint32_t)(t - trk) % NTRK], ct = smq(t, SK_CUT) + m->cutoff;   /* (smooth.c: Q8) */
    int32_t cut = smq(t, SK_KTR) * (v->pitch16 - 60 * 16) >> 12;
    {
        int32_t fe = v->s[2], fs = v->s[3], sus = smq(t, SK_FESUS) << 9;
        if (!v->gate)
            fs = 4;
        if (fs == 1) {
            fe += (int32_t)SM_TABL(ENV_LIN, smq(t, SK_FEATK));
            if (fe >= (1 << 24)) { fe = 1 << 24; fs = 2; }
        } else if (fs == 2) {
            fe = p[P_FE_DEC] ? fe + mulq16(sus - fe, SM_TAB(ENV_EXP, smq(t, SK_FEDEC))) : sus;
        } else if (fs == 4) {
            fe -= mulq16(fe, SM_TAB(ENV_EXP, smq(t, SK_FEREL)));
        }
        fe = clamp(fe, 0, 1 << 24);
        v->s[2] = fe;
        v->s[3] = fs;
        cut += ((fe >> 9) * smq(t, SK_FEAMT)) >> 14;
        if (v == &t->v[t->m_vi])
            t->m_fenv = fe >= (1 << 24) ? 32767 : fe >> 9;   /* (FENV, a matrix source: mod.c) */
    }
    int32_t drive = 32768 + smq(t, SK_DRV) * 2, fdrv = smq(t, SK_DRV), ic1 = v->s[0], ic2 = v->s[1];
    int32_t mo = flt_mo8(smq(t, SK_LN1)), res = smq(t, SK_RES);
    mono_flt_t flt;
    for (i = 0; i < n; i++) {
        if (!(i & 7u)) {                                /* every 8 samples: a step of the glide */
            mono_glide(cs, ct);
            mono_fcoef(&flt, *cs - 1 + cut, res);
        }
        int32_t a = mono_osc(w1, &v->ph[0], inc1, pw, &v->s[4], &v->s[6]);
        int32_t b = mono_osc(w2, &v->ph[1], inc2, 0u, &v->s[5], &v->s[7]);   /* (PW: osc 1 only) */
        int32_t y = a + (((b - a) * mixq) >> 14);
        int32_t s = osc_pulse(v->ph[2], incs, 0x80000000u);
        v->ph[2] += incs;
        y = (y * 3 + ((s * sublv) >> 15) * 2) >> 2;     /* (osc 3/4, the sub up to 1/2: room before the clip) */
        if (sat)
            y = softclip((int32_t)(((int64_t)y * drv) >> 15));
        if (fdrv)
            y = softclip(((y >> 2) * (drive >> 2)) >> 11);
        y = mono_filter(&flt, mo, FW(y), &ic1, &ic2);
        out[i] += voice_amp_w(y, m, i);
    }
    v->s[0] = ic1;
    v->s[1] = ic2;
}

static const preset_t MONO_PRESETS[1] = {   /* a plain saw: the filter open, nothing else */
    {"SAW", {0, 0, 0, 0, 0, 0, 0, 0}, {0, 64, 127, 20}, 0, 1, FX(0, 0, 0, 0), PAT(0)},
};

static void mono_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    RAMCALL(mono_run)(t, v, out, n, m, mono_ratio(t->p[P_E3] * 64 + ((smq(t, SK_E2) + 128) >> 8)));   /* (FINE smooth.c's) */   /* (the ratio's sums stay in the flash) */
}

static const engine_t ENG_MONO = {
    .name = "MONO",
    .page_title = {"OSC 1", "OSC 2"},
    .edit = {{"WAVE", F_ENUM, 0, MONO_NW - 1, 0, N_MWAVE, 0}, {"MIX", F_INT, 0, 127, 0, 0, 0},
             {"FINE", F_BIPCT, -64, 63, 0, 0, 0}, {"SEMI", F_INT, 0, 24, 0, 0, 0},
             {"SUB", F_ENUM, 0, 2, 0, N_MSUB, 0}, {"SUBVL", F_INT, 0, 127, 0, 0, 0}, {"PW", F_INT, 0, 127, 0, 0, 0},
             {"MACH", F_ENUM, 0, 0, 0, N_MMACH, 0}},
    .presets = MONO_PRESETS,
    .npresets = 1,
    .note_on = mono_note_on,
    .render = mono_render,
    .knob = {P_E0, P_E1, P_E2, P_E3},
    .poly = 1,
    .keep = 0xF3u,                                      /* (a retrigger: the filter and the sync partners go on) */
};
