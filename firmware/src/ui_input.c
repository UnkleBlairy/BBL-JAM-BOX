/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Felucca UI input: LEDs, knobs and buttons, SEQ step entry, panel setup. */
/* ----------------------------------------------------------- LEDs --- */
/* The LED picture is built off-line and copied one byte per column: clearing
 * and relighting would let the 10 kHz scan catch the dark gap and flicker. */
#if BOARD_SMK37
/* SMK-37 Pro: one flag per id. Ids 0..18 are the button LEDs (smk_input.h); the note keys (no LEDs of their own)
 * take LED_KEY0 + k: ui_leds shows the white keys F3..G5 on the 16 RGB pads (smk_input.h SMK_WHITE_NOTE) */
#define LED_BUF 64u
#define LED_KEY0 32u
static void led_pos_init(void) {}
static void led_put(uint8_t *nl, uint32_t id, int on)
{
    if (id < LED_BUF && on)
        nl[id] = 1;
}
static void led_clear(uint8_t *nl, uint32_t id)
{
    if (id < LED_BUF)
        nl[id] = 0;
}
#else
#define LED_BUF FM1_NCOL
#define LED_KEY0 14u                               /* the note keys' ids: 14..40 */
static uint8_t led_pos[41];                        /* (col << 3) | row bit, 0xFF = none */

static void led_pos_init(void)
{
    uint32_t id, p, r;
    for (id = 0; id < 41u; id++) {
        led_pos[id] = 0xFF;
        for (p = 0; p < FM1_NCOL; p++)
            for (r = 1; r < 5u; r++)
                if (FM1_KEYMAP[r][p] == (int8_t)id)
                    led_pos[id] = (uint8_t)((p << 3) | r);
    }
}

static void led_put(uint8_t *nl, uint32_t id, int on)
{
    uint8_t q = led_pos[id];
    if (q != 0xFF && on)
        nl[q >> 3] |= (uint8_t)(1u << (q & 7u));
}

/* PLAY's second, green LED: not in the key matrix (no key there), found on the hardware at column 8, row PA9 (bit 1) */
#define LED_PLAY_GREEN ((8u << 3) | 1u)
static void led_clear(uint8_t *nl, uint32_t id)
{
    uint8_t q = led_pos[id];
    if (q != 0xFF)
        nl[q >> 3] &= (uint8_t)~(1u << (q & 7u));
}
#endif

static const uint8_t FAM_BTN[FAM_COUNT] = {B_HOME, B_ENV, B_LFO, B_EDIT, B_HOME, B_FX, B_GLO, B_SAVE,   /* (the FX and EDIT
                                                                     * buttons swapped: the FX button is the engine's
                                                                     * sound pages (OSC), the EDIT button the effects) */
                                           B_ARP, B_SEQ, B_HOME,    /* MIXER: HOME's (1.2); REC is transport; */
                                           B_SCL};                  /* FAM_SCL has no pages (HOME's: never tapped); the SCL
                                                                     * button opens FAM_FLT, the engine's FLT / TONE page */

static uint32_t cur_fam(void) { return ui.home ? FAM_HOME : cur_page()->fam; }

static int32_t accel(uint32_t role, int32_t s, int32_t range);
/* the OCT LEDs, bit 0 OCT- lit, bit 1 OCT+ lit, OCT_BREATH OCT+ breathing (can be pressed: dark .. ~60 %,
 * hal/fm1_input.h fm1_led_breath, #119). In the dialogs and on action pages OCT- (back) is lit and OCT+ breathes
 * while it would do something; the menu: on a value row OCT- and OCT+ both breathe while that way has a value to go to,
 * on CALIBRATION / ABOUT OCT+ breathing alone (opens), in ABOUT OCT- lit (back); elsewhere the octave shift */
#define OCT_BREATH 4u
#define OCT_BREATH_DN 8u                                /* OCT- breathing (the menu: the previous value) */
/* the page button of the page that has DEST d (0xFF: none shown) */
static uint32_t tm_btn(uint32_t d)
{
    uint32_t i, k;
    for (i = 0; d && i < NPAGES; i++)
        if (page_visible(i))
            for (k = 0; k < 4u; k++)
                if ((fxl_sel ? tm_fxmd(&PAGES[i], k) : tm_md(&PAGES[i], k)) == d)   /* (the FX track: its LFOs') */
                    return FAM_BTN[PAGES[i].fam];
    return 0xFFu;
}

static void layer_kill(void);                         /* (ui_buttons.c) */
static int clip_paste_ready(void);                      /* (below: copy / paste a trig) */
/* SIMPLE: what a held button does (gb_hint): SEQ, OCT+ (not under a dialog, SAVE, PERF's own keys) */
/* SEQ held TM_MS: picking PARAM / LOCKS (seq_pick), as LFO's DEST: it stays when let go (the pages can change) until a
 * knob turned (PARAM for it, seq_knob), a white key (LOCKS, seq_white), or SEQ tapped (cancel: seq_eat, no toggle) */
static uint8_t seq_pick, seq_eat, seq_used;            /* seq_used: this hold of SEQ has picked already: picking doesn't come back over it */
static int sl_pop(void);
static void hint_poll(void)
{
    static uint32_t t0[2];
    static const uint8_t HB[2] = {B_SEQ, B_OCTUP};
    uint32_t i, h = 0;
    for (i = 0; i < 2u; i++) {
        uint32_t dn = (fm1_in.buttons >> panel.btn[HB[i]]) & 1u;
        if (!dn) {
            t0[i] = 0;
            if (i == 0u)
                seq_used = 0;
        } else if (!t0[i])
            t0[i] = fm1_ms | 1u;
        else if (i == 0u) {                             /* SEQ: picking */
#if BOARD_SMK37
            if (!h && !seq_used && smk_seq_pads && (int32_t)(fm1_ms - t0[i]) >= (int32_t)TM_MS)
                h = 1;                                  /* (the Elite: the pads' hint, no picking: SEQ + pad 5..8) */
            continue;
#endif
            if (!seq_pick && !seq_eat && !seq_used && (int32_t)(fm1_ms - t0[i]) >= (int32_t)TM_MS && !ui.confirm && !gbsv_keys_on()) {
                seq_pick = 1;
                seq_used = 1;
                layer_kill();                           /* (its release: no tap) */
            }
        } else if (!h && (int32_t)(fm1_ms - t0[i]) >= (int32_t)HINT_MS && !ui.confirm && !gbsv_keys_on()) {   /* (signed: t0 is | 1) */
            h = i + 1u;
        }
    }
    if (ui.confirm || gbsv_keys_on() || pm_page())
        seq_pick = 0;
    if (seq_pick)
        h = 1;
    (void)sl_pop();                                     /* (two steps held: they stay when let go) */
    if (!h && clip_paste_ready())
        h = 3;                                          /* (an empty step held, a trig copied) */
    if (h != gb_hint)
        ui.force = 1;
    gb_hint = (uint8_t)h;
}

/* SIMPLE, FILL MODE: PLAY pressed while playing arms it (fill_arm); held FILL_MS it is FILL (seq.c seq_fill: FILL trigs
 * play, a step entered gets FILL, ui_gb.c's banner), let go sooner it stops as ever */
#define FILL_MS 500u
/* SIMPLE, CLEAR ALL (cla_poll): OCT- held CLA_MS alone = "CLEAR ALL? / PRESS OCT+"; OCT+ then = a fresh start: every
 * track's steps and locks, the FX lane, the LOCKS keys gone, the power-on sounds, FX and mix back (macros, tempo stay);
 * OCT- let go = cancel. In SEQ mode a short OCT- = the track (the
 * FX lane on the FX track), done when let go */
#define CLA_MS 1000u
static int8_t cla_oct;                                  /* (the octave before OCT- went down: KEY mode's press takes one off) */
static void cla_clear(int all)
{
    uint32_t a, i;
    if (all)
        xf_leave(XF_ALL);
    if (all || fxl_on()) {
        int16_t fl = fxl.len;                           /* (its LEN stays) */
        memset(&fxl, 0, sizeof fxl);
        fxl.len = fl;
        fxl_refresh();
    }
    if (!all && fxl_on()) {
        ui_message("FX CLEARED");
        return;
    }
    if (all) {                                          /* a fresh start: the power-on sounds, FX and mix too */
        for (i = 0; i < G_COUNT; i++)                   /* (not the tempo, swing, clock, tuning, MIDI routing) */
            if (i != G_BPM && i != G_SWING && i != G_CLOCK && i != G_TUNE && i != G_ROUTE)
                song.g[i] = GP[i].def;
        undo_depth++;                                   /* (no undo copies: main.c felucca_init's way) */
        for (a = 0; a < NTRK; a++) {
            track_t *t = &trk[a];
            kit_undo(t);                                /* (the LOCKS keys go: their sound is gone) */
            for (i = 0; i < 16u; i++)
                kit[a][i].n = 0;
            fm1_irq_off();
            track_defaults(t);                          /* (its steps and locks too) */
            fm1_irq_on();
            set_engine_of(t, ENGI_DIGITAL);
            apply_preset_to(t, TRK_DEF[a]);
            if (TRK_MACH[a] != 0xFFu)
                machine_set(t, TRK_MACH[a]);
            acid_reset(&acid[a]);                       /* (ACID off, its stages back) */
            lastc[a] = 0;                               /* (new steps: middle C again) */
        }
        undo_depth--;
        panic_req |= (uint8_t)((1u << NTRK) - 1u);
        ui_message("ALL CLEARED");
        return;
    }
    if (acid_kon()) {                                   /* ACID: the track's stages back to the start (it plays on) */
        acid_t *ac = acid_of(song.sel);
        uint8_t pl = ac->play;
        acid_reset(ac);
        ac->play = pl;
        ui_message("ACID CLEARED");
        return;
    }
    for (i = 0; i < NSTEP; i++)
        step_clear(&TSEL->step[i]);
    motion_clear(TSEL);                                 /* (its locks and automation too) */
    memset(slide[song.sel % NTRK], 0, sizeof slide[0]);
    lastc[song.sel % NTRK] = 0;                         /* (new steps: middle C again, till a key is played) */
    ui_message("TRACK CLEARED");
}
/* members' ask (pre v1): hold OCT- (alone) and the knobs whose parameter has automation on this track show inverted
 * (as a step's locks); turn one and its automation is gone (its locks stay; SAVE held brings it back). The OCT- hold
 * then does nothing else: the octave as before, no track clear, no CLEAR ALL. */
static uint8_t oa_used;                                 /* (a knob was cleared in this OCT- hold) */
static uint32_t oa_id(uint32_t k)                       /* KNOB k's automation id on the page shown, 0xFF none */
{
    int16_t *vp;
    const param_desc_t *d = page_desc(cur_page(), k, &vp);
    uint32_t id;
    if (!d || !vp)
        return 0xFFu;
    if (vp >= TSEL->p && vp < TSEL->p + P_COUNT)
        id = (uint32_t)(vp - TSEL->p);
    else if (vp >= song.g && vp < song.g + G_COUNT)
        id = motion_gid((uint32_t)(vp - song.g));
    else
        return 0xFFu;
    return id < MOTION_N && motion_param(id) ? id : 0xFFu;
}
static int oa_on(void)
{
    return FELUCCA_SIMPLE && fm1_in.buttons == (1u << panel.btn[B_OCTDN]) && !KEYS_HELD && !ui.confirm && !ui.home &&
           !tm_dn && !fxl_on() && motion_count(TSEL) != 0u;
}
static void oa_turn(uint32_t k)
{
    uint32_t id = oa_id(k);
    int16_t *vp;
    const param_desc_t *d = page_desc(cur_page(), k, &vp);
    if (!oa_used) {
        oa_used = 1;
        song.octave = cla_oct;                          /* (KEY mode: the press took one off) */
        cla_st = 0;
        ui.msg_t = 0;
    }
    if (id == 0xFFu || !motion_auto_has(TSEL, id)) {
        ui_message("NO AUTOMATION");
        return;
    }
    motion_undo_take(TSEL, 0x200u | k);
    (void)motion_clear_auto(TSEL, id);
    motion_undo_done(TSEL);
    ui_say(d && d->label ? d->label : "KNOB", " CLEARED");
    ui.force = 1;
}
#define CLR2_MS 800u                                    /* OCT- again this soon: the clear (one press can't lose a pattern) */
static void cla_poll(uint32_t pressed)
{
    static uint32_t t0, t1;
    static uint8_t t1_on;                               /* (t1: the first press, for this track / the FX track) */
    static int8_t oct1;                                 /* (the octave before the first press: back after the clear) */
    uint32_t dn = panel.btn[B_OCTDN], on = fxl_on() ? NTRK : song.sel;
    if ((pressed >> dn) & 1u) {
        t0 = fm1_ms | 1u;
        oa_used = 0;
        ui.force = 1;                                   /* (the inverted knobs: oa_on) */
    }
    if (!((fm1_in.buttons >> dn) & 1u) && oa_used) {     /* (a knob's automation cleared in this hold: nothing else) */
        oa_used = 0;
        cla_st = t0 = t1 = 0;
        ui.force = 1;
        return;
    }
    if (!((fm1_in.buttons >> dn) & 1u)) {
        if (cla_st == 1u) {
            if (t1 && t1_on == on && (int32_t)(fm1_ms - t1) < (int32_t)CLR2_MS) {
                cla_clear(0);
                song.octave = oct1;                     /* (members: the next take came out 2 octaves down) */
                t1 = 0;
            } else {
                t1 = fm1_ms | 1u;
                t1_on = (uint8_t)on;
                oct1 = cla_oct;
                ui_message("OCT- AGAIN TO CLEAR");
            }
        } else if (cla_st == 2u) {
            ui_message("CANCELLED");
            ui.force = 1;
        }
        cla_st = t0 = 0;
        return;
    }
    if (!t0 || oa_used || cla_st >= 2u || (int32_t)(fm1_ms - t0) < (int32_t)CLA_MS)
        return;
    if ((fm1_in.buttons & ~(1u << dn)) || KEYS_HELD || tm_dn || ui.home || ui.confirm) {
        t0 = 0;                                         /* (OCT- with something else: not this) */
        return;
    }
    cla_st = 2;
    song.octave = cla_oct;                              /* (KEY mode: the octave as before the hold) */
    ui.msg_t = 0;
    ui.force = 1;
}
static uint8_t fill_arm;
static uint32_t fill_t0;
#define PANIC_MS 400u                                   /* stopped, PLAY again this soon: every sound off (seq.c panic) */
static uint32_t stop_ms;                                /* (fm1_ms | 1 of the last stop by PLAY, 0 none) */
static void fill_poll(void)
{
    uint32_t dn = (fm1_in.buttons >> panel.btn[B_PLAY]) & 1u;
    if (!fill_arm)
        return;
    if (dn && song.playing) {
        if (!seq_fill && fm1_ms - fill_t0 >= FILL_MS) {
            seq_fill = 1;
            ui.force = 1;
        }
        return;
    }
    if (!seq_fill && song.playing) {
        transport_req = 2;                              /* (a tap: stop) */
        stop_ms = fm1_ms | 1u;
    }
    if (seq_fill)
        ui.force = 1;
    seq_fill = 0;
    fill_arm = 0;
}

/* SIMPLE, touch modulation (ui.c tm_*): every input pass, LFO held or not; OCT- with it takes the routing off */
static const uint8_t TM_BTN[3] = {B_LFO, B_ENV, B_SCL};
static uint8_t tm_eat;                                  /* the buttons whose release opens no page */
/* every pass: LFO / ENV / FILTER held TM_MS starts picking its DEST; it goes on when let go (the pages
 * can change) until a knob is picked and TM_SHOW_MS pass, or its button is tapped again (cancel), or OCT- (DEST off).
 * A button that started or ended picking opens no page when let go (eat) */
static uint32_t tm_poll(uint32_t pressed)
{
    static uint32_t t0[3];
    static uint8_t was;
#define eat tm_eat
    uint32_t i, held = 0, ok = FELUCCA_SIMPLE && !ui.confirm && !ui.uboot && !gbsv_keys_on();
    for (i = 0; ok && i < 3u; i++)
        held |= ((fm1_in.buttons >> panel.btn[TM_BTN[i]]) & 1u) << i;
    if (fxl_sel)                                        /* (the FX track: only LFO picks; ENV, FILTER are pages) */
        held &= 1u;
    for (i = 0; i < 3u; i++) {
        uint32_t m = 1u << i;
        if ((held & m) && !(was & m)) {                 /* pressed (picking for another source: just its page) */
            t0[i] = tm_dn && tm_dn != i + 1u ? 0u : fm1_ms | 1u;
            if (tm_dn == i + 1u) {                      /* (its own button again: cancel) */
                tm_dn = 0;
                eat |= (uint8_t)m;
                t0[i] = 0;
                ui.force = 1;
            }
        }
        if (!(held & m) || (tm_dn && tm_dn != i + 1u))
            t0[i] = 0;
        else if (t0[i] && !(eat & m)) {
            if ((int32_t)(fm1_ms - t0[i]) >= (int32_t)TM_MS) {   /* (signed: t0 is | 1, it can be 1 ms ahead) */
                tm_dn = (uint8_t)(i + 1u);
                tm_k = 0xFFu;
                tm_fxc = !song.g[G_F1DEST] ? 0u : !song.g[G_F2DEST] ? 1u : tm_fxn;   /* (FX track: a free LFO, else in turn) */
                eat |= (uint8_t)m;
                ui.force = 1;
            }
        }
        if (eat & m) {                                  /* (its release: no page) */
            ui.pg_down &= (uint16_t)~(1u << panel.btn[TM_BTN[i]]);
            if (ui.ly)
                layer_kill();
            if (!(held & m))
                eat &= (uint8_t)~m;
        }
    }
    was = (uint8_t)held;
    if (!ok)
        tm_dn = 0;
    if (tm_dn && tm_k != 0xFFu && fm1_ms - tm_t >= TM_SHOW_MS) {
        tm_dn = 0;                                      /* (picked, set, left alone: done) */
        ui.force = 1;
    }
    i = tm_dn && tm_k != 0xFFu;
    if (i != tm_up)
        ui.force = 1;
    tm_up = (uint8_t)i;
    if (tm_dn && ((pressed >> panel.btn[B_OCTDN]) & 1u)) {
        char m[24];
        *tm_amt() = 0;
        if (fxl_sel)
            *tm_fxd() = 0;
        else
            tm_slot(TSEL)[1] = 0;
        str_cpy(m, TM_NAME[fxl_sel ? 3u + tm_fxk() : tm_dn - 1u], sizeof m);
        str_cpy(m + str_len(m), " DEST OFF", sizeof m - str_len(m));
        ui_message(m);
        tm_dn = 0;
        ui.force = 1;
        pressed &= ~(1u << panel.btn[B_OCTDN]);
    }
    return pressed;
#undef eat
}
/* KNOB k turned s with a source held: the first turn of a knob makes it the DEST (AMT from the centre), more turns the AMT */
static void tm_turn(uint32_t k, int32_t s)
{
    int16_t *p = tm_slot(TSEL), src = TM_SRC[(tm_dn - 1u) % 3u];
    uint32_t d = ui.home ? 0u : fxl_sel ? tm_fxmd(cur_page(), k) : tm_md(cur_page(), k);
    if (!d)                                             /* (MACH, the SEQ / ARP / CLOCK knobs: nothing) */
        return;
    if (fxl_sel) {                                      /* the FX track: its LFO's DEST and AMT */
        if (tm_k == 0xFFu) {                            /* the pick: a knob an LFO already has = that LFO's AMT; else this one, the other next */
            if (song.g[G_F1DEST] == (int16_t)d)
                tm_fxc = 0;
            else if (song.g[G_F2DEST] == (int16_t)d)
                tm_fxc = 1;
            else
                tm_fxn = (uint8_t)!tm_fxc;
        }
        if (*tm_fxd() != (int16_t)d) {
            *tm_fxa() = 0;
            *tm_fxd() = (int16_t)d;
        } else if (tm_k == k) {
            *tm_fxa() = (int16_t)clamp(*tm_fxa() + accel(EN_K1 + k, s, 127), -64, 63);
        }
    } else if (p[1] != (int16_t)d || p[0] != src) {
        p[2] = 0;                                       /* (the ISR: no amount until it is all set) */
        p[1] = (int16_t)d;
        p[0] = src;
    } else if (tm_k == k) {
        p[2] = (int16_t)clamp(p[2] + accel(EN_K1 + k, s, 127), -64, 63);
    }
    tm_k = (uint8_t)k;
    tm_t = fm1_ms;
    ui.force = 1;
}

/* MOMENTARY (1.2, Discussions #72 / #73): LFO held, the knobs' changes are temporary. KNOB 1..4 on HOME and on the
 * sound and FX pages (a value of the selected track or a global sound / FX one, as edit_param sets it; MIXER's LEVEL
 * PAN REV MUTE too, #195; not on the action pages, the lists, STEP, AUTOMATION or SONG, where the knobs pick) change
 * their value as ever, and each value turned is put back as it was when LFO is let go: hold LFO, sweep the filter,
 * let go, it snaps back. OCT+ while
 * LFO is still held KEEPS them (the changes stay, nothing is put back; OCT+ breathes while something would go back;
 * LFO has no LED). LFO's tap (its page) is dropped once any knob turned with it; LFO alone still opens LFO. Temporary
 * turns are not recorded as automation (motion_capture) and take no undo; a sound or project load meanwhile (the
 * PRESETS knob, the editor, a song's section) puts that track's values (and the global ones) back first (mom_back: the
 * undo copy holds the sound as it was, the load's sound stays after). The menu, a dialog, NAME or a layer opening put
 * them back too. Up to MOM_N values at a time ("MOMENTARY FULL" past them: the turn does nothing). LFO held did
 * nothing (it is no layer; OCT- is the octave and a layer's UNDO, so not it), so no gesture changes: LFO + a knob
 * turned opened LFO's page on release before, and edited the page under it for good. The values: ui.c mom */
static int mom_down(void)                              /* SIMPLE: OCT+ held (OCT- keeps); else LFO held (OCT+ keeps) */
{
    return ((fm1_in.buttons >> panel.btn[FELUCCA_SIMPLE ? B_OCTUP : B_LFO]) & 1u) && !ui.confirm && !ui.uboot;
}
#define MOM_KEEP (FELUCCA_SIMPLE ? B_OCTDN : B_OCTUP)
/* KNOB k turned s with LFO held: 1 = taken (a momentary value, or refused full), 0 = not a momentary value (the turn
 * goes as ever: the column picks, steps, acts) */
static int mom_turn(uint32_t k, int32_t s)
{
    const page_t *pg = cur_page();
    const param_desc_t *d;
    int16_t *vp = 0;
    uint32_t i, g;
    const track_t *t = ui.home ? home_trk(k) : TSEL;     /* (HOME LEVELS: KNOB k is track k's) */
    if (ui.home) {
        d = home_param(k, &vp);
    } else if (pg->scope == SC_TRK && !lock_held()) {  /* MIX: KNOB k's track's level or pan (tracks_edit) */
        uint32_t tk = pg->id[k & 3u], id = tk & MIX_PAN ? P_PAN : P_LEVEL;
        if ((tk & ~MIX_PAN) >= NTRK)
            return 0;
        t = &trk[tk & ~MIX_PAN];
        vp = &trk[tk & ~MIX_PAN].p[id];
        d = &TP[id];
    } else if (FELUCCA_SIMPLE && pg->graph == GR_PERF) {   /* PERF: KNOB 2..4 the DJ filter, the comb's MIX, TUNE */
        static const uint8_t GK[3] = {G_MIDI, G_SYNC, G_CRATE};   /* (edit_param's; KNOB 1, the FADE, no) */
        if (k == 0u)
            return 0;
        vp = &song.g[GK[(k - 1u) % 3u]];
        d = &GP[GK[(k - 1u) % 3u]];
    } else {
        if (lock_held() || !(pg->scope == SC_TRACK || pg->scope == SC_ENGINE || pg->scope == SC_GLOBAL) ||
            pg->graph == GR_EVENTS || pg->graph == GR_SONG || pg->graph == GR_BROWSE || pg->graph == GR_USER ||
            pg->graph == GR_PATS || (pg->graph == GR_SLICES && k < 2u) || (pg->graph == GR_MOD && k == 0u))
            return 0;
        d = page_desc(pg, k, &vp);
    }
    g = vp && vp >= song.g && vp < song.g + G_COUNT ? (uint32_t)(vp - song.g) : G_COUNT;
    if (!d || !vp || d->max == d->min ||
        !((vp >= t->p && vp < t->p + P_COUNT) || (g < G_COUNT && g != G_CLOCK && g != G_TUNE && g != G_ROUTE)))
        return 0;                                      /* (only the values a sound and the FX are: no CLK, no actions) */
    for (i = 0; i < mom.n && mom.vp[i] != vp; i++)
        ;
    if (i == mom.n) {                                  /* the first turn of this value: what it was */
        if (mom.n >= MOM_N) {
            ui_message("MOMENTARY FULL");
            return 1;
        }
        mom.vp[i] = vp;
        mom.v[i] = *vp;
        mom.n++;
        if (i == 0u && !FELUCCA_SIMPLE)                 /* (SIMPLE: the TEMP CHANGE banner, ui_gb.c) */
            ui_message("MOMENTARY  [OCT+] KEEP");
    }
    sm_turn(vp);                                        /* (smooth.c) */
    *vp = (int16_t)param_turn(d, *vp, accel(EN_K1 + k, s, d->fmt == F_ENUM ? 0 : d->max - d->min));
    return 1;
}


static uint32_t oct_leds(void)
{
    if (ui.confirm)                                     /* a dialog: OCT- cancels, OCT+ (breathing) does it */
        return 1u | OCT_BREATH;
    if (mom.n && mom_down())                            /* MOMENTARY: OCT+ (SIMPLE: OCT-) keeps the changes */
        return FELUCCA_SIMPLE ? 2u : (song.octave < 0 ? 1u : 0u) | OCT_BREATH;
    return (song.octave < 0 ? 1u : 0u) | (song.octave > 0 ? 2u : 0u);
}


/* SIMPLE, the step keys (SEQ): the white keys light where the selected track has a step (the playing step inverted),
 * the black keys the selected track */
static int gbs_trigless(const track_t *t, uint32_t p)   /* step p: no note, a lock (a trigless lock) */
{
    return p < NSTEP && !(t->step[p].time == ST_NOTE && t->step[p].n) &&
           (t->step[p].time == ST_LOCK || ((motion_lock_steps(trk_index(t)) >> p) & 1u));
}
#define GBS_PG (NTRK + 1u)                               /* black key 8: page 1 (the keys after the track and FX keys) */
static uint32_t gbs_base(void);
static uint32_t fxl_leds(uint32_t *br)                   /* the FX lane: its trigs (the play position flips one), key 7, */
{                                                        /* its page keys as a track's */
    uint32_t k, m = 0, len = fxl_len(), ph = song.playing ? fxl_pos : 0xFFu, b = gbs_base(), npg = (len + 15u) / 16u;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k), on;
        if (!key_black(k))
            on = b + p < len && (((fxl.trig >> (b + p)) & 1u) ^ (uint32_t)(b + p == ph));
        else if (p >= GBS_PG && p < GBS_PG + npg) {
            on = p - GBS_PG == ui.bank;
            if (br && npg == 1u && ph != 0xFFu)        /* (one page: its key breathes while playing) */
                on = 0;
            if (br && !on && ph != 0xFFu && p - GBS_PG == ph / 16u)
                *br |= 1u << k;
        } else
            on = p == NTRK;
        m |= on << k;
    }
    return m;
}
/* SIMPLE, SEQ mode: the step keys show one page of 16 (ui.bank; black keys 8..11 pick it, LEN up to 64): the first
 * step of the page shown (onto the last page there is when LEN got shorter); the FX lane's the same way */
static uint32_t gbs_base(void)
{
    uint32_t len = sq_len() > 0u ? sq_len() : 1u;
    if (ui.bank * 16u >= len)
        ui.bank = (uint8_t)((len - 1u) / 16u);
    return ui.bank * 16u;
}
static uint32_t sl_k2, sl_k4, sl_k8;                     /* keys at 1/2, 1/4, 1/8 of lit (a slide's light; sgrid_leds) */
static uint32_t sgrid_leds(uint32_t *br)                 /* (*br: the trigless steps, breathing) */
{
    const track_t *t = TSEL;
    uint32_t k, m = 0, len = (uint32_t)t->p[P_SLEN], b, npg = (len + 15u) / 16u, ppg;
    uint8_t sw8[16] = {0};
    if (fxl_on())
        return fxl_leds(br);
    b = gbs_base();
    uint32_t ph = song.playing && t->seq_idx < len ? t->seq_idx : 0xFFu;
    ppg = ph != 0xFFu ? ph / 16u : 0xFFu;                /* (the page playing) */
    sl_k2 = sl_k4 = sl_k8 = 0;
    if (ph != 0xFFu) {                                   /* a slide's steps, playing: each fades out over a beat behind the */
        uint32_t bs = beat_samples(), step = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), ph), s;   /* cursor (Blair) */
        for (s = 0; s < len && s < NSTEP; s++) {
            uint32_t to = slide[song.sel % NTRK][s].to, q;
            if (to <= s || to > len)
                continue;
            for (q = s; q < to; q++) {
                uint32_t d = (ph + len - q) % len, e;
                if (q < b || q >= b + 16u || !d || (q > ph && !t->gb_loop))
                    continue;                            /* (the cursor's on it, or hasn't been there yet) */
                e = (d - 1u) * step + (t->seq_pos < step ? t->seq_pos : step - 1u);
                if (e < bs)
                    sw8[q - b] = (uint8_t)(e / (bs / 256u + 1u) + 1u);
            }
        }
    }
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k), i = b + p, on;
        if (!key_black(k)) {
            on = i < len && t->step[i].time == ST_NOTE && t->step[i].n != 0u;
            on ^= (uint32_t)(i == ph);
            if (br && i < len && (gbs_trigless(t, i) || (t->step[i].time == ST_NOTE && t->step[i].n &&
                                                         gb_tc(&t->step[i]) == GB_TC_FILL))) {
                *br |= 1u << k;                         /* (trigless, FILL: breathing, not lit) */
                on = i == ph;
            }
            if (p < 16u && sw8[p]) {                     /* the slide's light: 1/2, 1/4, 1/8, then as it was; a */
                uint32_t x = sw8[p], lv = x < 32u ? 0u : x < 64u ? 1u : x < 128u ? 2u : 3u;   /* lit step dips the other way */
                if (br)
                    *br &= ~(1u << k);
                if (on)
                    lv = 3u - lv;
                else if (!lv)
                    lv = 1u;                             /* (its brightest is 1/2: lit is the step playing) */
                on = lv == 0u;
                if (lv == 1u)
                    sl_k2 |= 1u << k;
                else if (lv == 2u)
                    sl_k4 |= 1u << k;
                else if (lv == 3u)
                    sl_k8 |= 1u << k;
            }
        } else if (p >= GBS_PG && p < GBS_PG + npg) {   /* the page keys: the one shown lit, the one playing */
            on = p - GBS_PG == ui.bank;                  /* (another) breathing; one page: its key breathes playing */
            if (br && npg == 1u && ppg != 0xFFu)
                on = 0;
            if (br && !on && p - GBS_PG == ppg)
                *br |= 1u << k;
        } else {
            on = p < NTRK ? p == song.sel : 0u;
        }
        m |= on << k;
    }
    return m;
}


/* the DRUM grid's keys that do something, bit k = key k (they glow with the idle LEDs, ui_leds): the page's steps
 * within LEN, the lane keys, ACC, the page keys while there is more than one page */
static uint32_t grid_glow(void)
{
    uint32_t k, m = 0, len = (uint32_t)TSEL->p[P_SLEN];
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        m |= (uint32_t)(!key_black(k) ? ui.bank * 16u + p < len : p < NLANE || p == GK_ACC || len > 16u) << k;
    }
    return m;
}

/* an ARP playing on any part flashes the ARP button on the beat, the bar's first beat longer: 1 lit, 0 dark,
 * 2 no ARP playing */
/* SIMPLE: a third of each beat lit (playing: on the beat; stopped: by the tempo) */
static uint32_t beat_flash(void)
{
    uint32_t bt = 60000u / (uint32_t)clamp(song.g[G_BPM], 20, 999);
    return song.playing ? beat_pos < beat_samples() / 3u : fm1_ms % bt < bt / 3u;
}
static uint32_t arp_led(void)
{
    uint32_t k, on = 0, b = beat_samples();
    if (FELUCCA_SIMPLE)                                 /* SIMPLE: the selected track's ARP on: it pulses with the beat */
        return arp_am(TSEL) == AM_OFF ? 2u : beat_flash();
    for (k = 0; k < NPART; k++)
        on |= arp_am(&trk[k]) && trk[k].nheld;
    return !on ? 2u : beat_pos < (beat_n ? b / 6u : b / 2u);
}

/* Discussion #81: the keys of the notes MIDI IN (USB and TRS, routed by ROUT) holds on track t, bit k = key k: as
 * play_leds, where the keys play that note at the octave now, the lowest key that gives it; a note no key plays is
 * not shown. Read from midi_control.c's own state (midi_note_held: the notes each channel holds for the track, the
 * pedal's too, and the tones of MIDI chords): no state here; nothing to do while MIDI holds none of the track's */
static uint32_t midi_leds(const track_t *t)
{
    uint32_t k, note, m = 0, seen[4] = {0, 0, 0, 0};
    if (!midi_owners[trk_index(t)])
        return 0;
    for (k = 0; k < 27u; k++) {
        note = kb_map(t, k);
        if (note > 127u || ((seen[note >> 5] >> (note & 31u)) & 1u))
            continue;                                   /* (silent, or a lower key gives it) */
        seen[note >> 5] |= 1u << (note & 31u);
        m |= (uint32_t)midi_note_held(t, note) << k;
    }
    return m;
}

/* the keys of the notes the selected track's sequencer and ARP sound now (#38), bit k = key k: where the keys
 * play that note (kb_map: the octave, TRN, QNT, an engine's own map), the lowest key that gives it (QNT SNAP
 * rounds the keys above down onto it); a note no key plays is not shown. A snapshot of the ISR's seq_notes /
 * arp_note (arp_ch): no state of its own, nothing to do while nothing sounds */
static uint32_t play_leds(void)
{
    const track_t *t = TSEL;
    uint8_t s[4 + NLANE + 4];
    uint32_t n = t->seq_n < 4u + NLANE ? t->seq_n : 4u + NLANE, i, k, note, used = 0, m = 0, hit;
    for (i = 0; i < n; i++)
        s[i] = t->seq_notes[i];
    if (t->arp_note)
        s[n++] = t->arp_note;
    for (i = 0; i < 3u; i++)                            /* (the ARP's CHORD) */
        if (t->arp_ch[i])
            s[n++] = t->arp_ch[i];
    for (k = 0; n && k < 27u; k++) {
        note = kb_map(t, k);
        for (i = 0, hit = 0; i < n; i++)
            if (s[i] == note && !((used >> i) & 1u)) {
                used |= 1u << i;
                hit = 1;
            }
        m |= hit << k;
    }
    return m | midi_leds(t);
}

/* Discussion #89: on SEQ > STEP (the piano roll; the DRUM grid has its own map) while stopped, the keys of the
 * notes stored in the cursor step, bit k = key k: as play_leds, where the keys play that note now (kb_map: the
 * octave, TRN, QNT), the lowest key that gives it; a note no key plays is not shown, nor a REST step's. Playing,
 * the keys show what plays (play_leds) instead. Read from the step: no state of its own */
static uint32_t step_leds(void)
{
    const track_t *t = TSEL;
    const step_t *st;
    uint32_t i, k, note, used = 0, m = 0;
    if (ui.home || ui.confirm || !song.seq_mode || cur_page()->graph != GR_ROLL || song.playing ||
        ui.cursor >= NSTEP)
        return 0;
    st = &t->step[ui.cursor];
    if (!st->n || st->time == ST_REST)
        return 0;
    for (k = 0; k < 27u; k++) {
        note = kb_map(t, k);
        for (i = 0; i < st->n && i < 4u; i++)
            if (st->note[i] == note && !((used >> i) & 1u)) {
                used |= 1u << i;
                m |= 1u << k;
            }
    }
    return m;
}

/* 1: the keys show a map of their own (NAME, a layer's map: SCL's scale, FX; the DRUM grid, SLICES), lit or
 * dark; 0: the keys held and the notes playing, over the idle glow */
static int keys_own(void)
{
    return grid_on();
}

/* Discussion #127 (1.2): MENU > SCALE LEDS ON, the keys of the selected track's scale (ROOT, SCALE), bit k = key k, as
 * the keys play now: the note a key gives with TRN (QNT SNAP / SEQ: the key's own note; the others round down onto
 * the scale); QNT WHITE every white key (they walk the scale; the black ones are silent). *root: the keys of the
 * scale's root. None where the engine maps the keys itself (DRUM's GM map, the slices): 0 there, and OFF */
static uint32_t scale_leds(uint32_t *root)
{
    const track_t *t = TSEL;
    const engine_t *e = ENGINES[eng_idx(t->eng_req)];
    uint32_t k, m = 0, r = 0, mask = scale_mask(t), note;
    int32_t pc;
    *root = 0;
    if (!(ui_rec_prefs & (PREF_SCALE_LEDS >> 8)))
        return 0;
    for (k = 0; k < 27u; k++) {
        if (e->keys && e->keys(t, k) >= 0)
            continue;
        if (t->p[P_QUANT] == QN_WHITE) {
            if ((note = kb_map(t, k)) > 127u)
                continue;                               /* (a black key: silent) */
            pc = (int32_t)note - KB_TRN(t);         /* (WHITE walks the scale before TRN) */
        } else {
            pc = 53 + (int32_t)k + KB_TRN(t);
        }
        pc = ((pc - t->p[P_ROOT]) % 12 + 12) % 12;
        m |= ((mask >> pc) & 1u) << k;
        r |= (uint32_t)(pc == 0) << k;
    }
    *root = r & m;
    return m;
}

static uint32_t pm_leds(void);
static uint32_t trk_keys(int playing);
static uint32_t par_leds(void);
static uint32_t kit_leds(void);
static uint32_t acid_leds(uint32_t *br);
static void acid_follow(void);
/* MENU > ANIM IDLE (1.2, Discussion #135): after IDLE_LEDS_MS without panel input (ui.c scrn.idle: a button or key
 * pressed or held, a knob turned; what SCREEN OFF counts) the LEDs play the idle animation (hal/fm1_led_anim.h
 * fm1_idle_level: a soft light drifting over the keys and back, the buttons breathing with it; the scan draws it,
 * hal/fm1_input.h fm1_led_idle_start). Only with nothing going on: stopped (no count-in, no song, nothing armed or
 * waiting to start), no layer (held or locked), menu, dialog, NAME or UPDATE countdown, no key held or lit by the
 * selected track (MIDI IN notes), not with ANIM OFF. Any input ends it at once and is not swallowed (as SCREEN OFF's
 * wake would be): a key or a button down ends it in the scan before its next frame (the press acts as ever), a knob
 * here (the turn acts as ever); so does the transport starting (MIDI Start, the editor) or anything above. 1 = it has
 * the LEDs (ui_leds writes none). A dialog or the count-in count as input, as for SCREEN OFF (ui.c scr_frame) */
#define IDLE_LEDS_MS 60000u
static int idle_leds(void)
{
    int due = (ui_idle & 1u) && !(ui_prefs & PREF_ANIM_OFF) && !song.playing && !seq_counting() &&
              !song.rec && !transport_req && !ui.confirm && !ui.uboot &&
              !(KEYS_HELD | fm1_in.buttons) && !panel_moved && !play_leds() && fm1_ms - scrn.idle >= IDLE_LEDS_MS;
    if (!due) {
        if (fm1_led_idle_on())
            fm1_led_anim_stop();
        return 0;
    }
    if (!fm1_led_anim_on())                            /* (not over the power-on sweep) */
        fm1_led_idle_start(settings_leds == LEDS_DIM || settings_leds == LEDS_DIM_LO);
    return fm1_led_idle_on();
}
/* the key LEDs, bit k = key k: NAME's keys, the layer's map, the DRUM grid, else the keys held and the notes
 * the selected track's sequencer, ARP and MIDI IN play, on STEP while stopped the cursor step's notes (#89; and
 * on SLICES the keys of the selected slice; on SONG the key of the cell's slot, 1.2) */
static uint32_t key_leds(uint32_t *br)                 /* (*br: a layer's keys that breathe, layer_leds) */
{
    uint32_t c;
    if (br)
        *br = 0;
    c = gbsv_keys_on() ? gbsv_leds() : steps_on() ? sgrid_leds(br) : par_on() ? par_leds() | (fm1_in.notes & ~kb_layer) :
        kit_on() ? kit_leds() | (fm1_in.notes & ~kb_layer) :
        acid_kon() ? acid_leds(br) :
                 pm_page() ? (fm1_in.notes & ~kb_layer) | pm_leds() :   /* PERF: the macros only, not the track's notes (Blair) */
                 (fm1_in.notes & ~kb_layer) | play_leds() | step_leds();
    if (FELUCCA_SIMPLE && fxl_sel && song.grid == 1u && (fm1_in.notes & key7_bit())) {   /* black key 7 held: the tracks that follow ALL lit */
        uint32_t k;
        c &= ~trk_keys(0);
        for (k = 0; k < 27u; k++)
            if (key_black(k) && key_place(k) < NTRK && !((song.g[G_A_OUT] >> key_place(k)) & 1))
                c |= 1u << k;
    }
    if (FELUCCA_SIMPLE && kb_octup && !gbsv_keys_on())  /* OCT+ held (the mutes): the tracks not muted lit */
        c = (c & ~trk_keys(0)) | trk_keys(1);
    return c;
}

/* The LEDs: lit = active (the page's family, PLAY / REC running, the keys held or playing, a map's keys), the ARP
 * beat flashes, the ones that can be pressed breathe (#119: the open layer's button, OCT+ when it would act, a
 * layer's keys; dark .. ~60 % of lit and back, hal/fm1_input.h fm1_led_breath, in every mode: never a hard blink in
 * a dark room; DIM LO up to ~30 %, DIM HI OFF INV ~60 %; with LEDS OFF it is the only glow; INV leaves it as it is,
 * between the dark active ones and the lit idle ones), every other button and key glows dim (#35: the
 * buttons of the black FM-1 can be found in the dark; hal/fm1_input.h fm1_led_dim, a short pulse each frame).
 * MENU > LEDS: DIM HI (default) that glow, DIM LO a darker one (fm1_led_dim_level), OFF no glow (as 1.0); INV
 * turns it around, as the stock firmware: the idle ones fully lit, the active ones dark, no glow (the ARP beat:
 * lit / dark). The keys' own maps (keys_own) stay lit or dark in every mode: their dark keys read as dark; only the
 * DRUM grid's keys that do something (grid_glow) glow under it, so STEP on a DRUM track is never a dark
 * keyboard (the steps of an empty pattern); on it the first step of each four (grid_beats: 1 5 9 13 of a page, where
 * no hit shows) glows steadier and brighter, so a bar's beats can be counted: DIM HI / DIM LO the mid level
 * (hal/fm1_input.h fm1_led_mid: lit 1 frame in 8, DIM LO in 12, over the glow), OFF and INV the glow alone (no
 * other key glows there). 1.2, MENU > SCALE LEDS ON (scale_leds; not over a map of the keys' own, nor on a DRUM or
 * SLICE track): the keys of the selected track's scale glow and the others are dark, the root's at the mid level, in
 * DIM HI, DIM LO and OFF alike (asked for: OFF only takes the other glow away); INV turns it around as it does the
 * rest: the root's keys lit, the scale's at the mid level, the others glowing; the keys held and playing as ever
 * (lit, INV dark). Each picture is built off-line and copied one byte per column, the
 * glow first: an LED going from lit to dim never has a dark frame */
#if BOARD_SMK37
/* SMK-37 Pro: an SMK button keeps its own function unless HARDWARE CALIBRATION gave it an FM-1 label */
static int smk_btn_free(uint32_t id)
{
    uint32_t b;
    for (b = 0; b < NB; b++)
        if (panel.btn[b] == id)
            return 0;
    return 1;
}

/* SMK-37 Pro: the picture of ui_leds on the panel. The 19 button LEDs are on / off: lit (nl) and breathing (nb) show
 * lit, the glow layers have no LED level here. The 16 RGB pads are the white keys F3..G5 (smk_input.h SMK_WHITE_NOTE)
 * in the theme's colour: lit full, breathing dark .. full and back (~1.1 s, as fm1_input.h), the mid level (nm: the
 * grid's beats, the scale's root) a quarter, the glow of a key that does something (og: the DRUM grid's lanes, sg:
 * SCALE LEDS) a sixteenth; the other keys' idle glow is off: off is off on the pads */
static void smk_pad_rgb(uint32_t pad, uint32_t c, uint32_t lv)   /* a pad in an RGB565 colour, lv of 256 */
{
    uint32_t r = (c >> 11) << 3 | (c >> 13), g = ((c >> 5) & 0x3Fu) << 2 | ((c >> 9) & 3u), b = (c & 0x1Fu) << 3 | ((c >> 2) & 7u);
    padled_set(pad, (uint8_t)(r * lv >> 8), (uint8_t)(g * lv >> 8), (uint8_t)(b * lv >> 8));
}
/* KEY mode: top row the mutes (lit = not muted), bottom row the trigs (the selected track bright, a hit white), pads
 * 7, 8 the repeats (white, full while held) */
static void smk_pads_key(void)
{
    static const uint8_t RP[4] = {6, 7, 14, 15};
    uint32_t i;
    for (i = 0; i < NTRK; i++) {
        uint32_t h = trk_hit_ms[i];
        smk_pad_rgb(i, trk[i].p[P_MUTE] ? 0u : gb_col[i], 256u);
        if (h && (int32_t)(fm1_ms - h) < 90)
            smk_pad_rgb(8u + i, 0xFFFFu, 256u);
        else
            smk_pad_rgb(8u + i, gb_col[i], i == song.sel && !fxl_sel ? 256u : 48u);
    }
    for (i = 0; i < 4u; i++)
        smk_pad_rgb(RP[i], 0xFFFFu, (perf_held >> i) & 1u ? 256u : 16u);
}
static uint32_t sq_len(void);
/* SEQ held: pads 1..4 the pages where the pads are steps (the one shown full, one in use a quarter, one that would be
 * added a glimmer), pads 5..7 the modes in their colours, breathing (the one it is in: lit): PINK LOCKS, GREEN ACID,
 * WHITE the steps (gb_ban_fill says so); PARAM is SEQ held + a knob turned */
#define SMK_MODE_COLS {GB_RGB(255, 92, 170), GB_RGB(72, 220, 110), GB_RGB(255, 255, 255), 0}
static void smk_pads_pages(uint32_t th, uint32_t br)
{
    static const uint16_t MC[4] = SMK_MODE_COLS;
    uint32_t i, len = sq_len(), npg = (len + 15u) / 16u;
    uint32_t cur = ui.sgrid == 3u ? 0u : ui.sgrid == 4u ? 1u : ui.sgrid == 1u ? 2u : 4u;
    uint32_t ppg = song.playing && !fxl_sel && TSEL->seq_idx < len ? TSEL->seq_idx / 16u : 0xFFu;   /* (playing) */
    for (i = 0; i < 16u; i++) {
        if (i < 4u)                                     /* (KEY mode too) shown lit, playing breathes, as the FM-1 */
            smk_pad_rgb(i, th, i * 16u >= len ? 12u : i == ui.bank && !(npg == 1u && ppg != 0xFFu) ? 256u :
                               i == ppg ? br + 2u : 64u);
        else if (i < 7u)
            smk_pad_rgb(i, MC[i - 4u], i - 4u == cur ? 256u : br + 2u);
        else
            smk_pad_rgb(i, 0u, 0u);
    }
}
static void smk_leds(const uint8_t *nl, const uint8_t *nb, const uint8_t *nm, const uint8_t *og, const uint8_t *sg)
{
    uint32_t c, th = T_THEME, br = (fm1_ms >> 2) & 0xFFu;
    uint32_t r = (th >> 11) << 3 | (th >> 13), g = ((th >> 5) & 0x3Fu) << 2 | ((th >> 9) & 3u), b = (th & 0x1Fu) << 3 | ((th >> 2) & 7u);
    br = br < 128u ? br * 2u : (255u - br) * 2u;        /* the breath: 0..254 over ~1 s */
    for (c = 0; c < SMK_NLED; c++)
        fm1_led[c] = (uint8_t)(nl[c] | nb[c]);
    if ((int32_t)(fm1_ms - padled_hold_until) < 0)      /* (console padtest has them) */
        return;
    for (c = 0; c < SMK_NPAD; c++) {                    /* white key c on its pad (the top row first) */
        uint32_t id = LED_KEY0 + SMK_WHITE_NOTE[c];
        uint32_t lv = nl[id] ? 256u : nb[id] ? br + 2u : nm[id] ? 64u : og[id] | sg[id] ? 16u : 0u;
        padled_set(SMK_PAD_OF_WHITE(c), (uint8_t)(r * lv >> 8), (uint8_t)(g * lv >> 8), (uint8_t)(b * lv >> 8));
    }
    if (smk_seq_pads && ((fm1_in.buttons >> panel.btn[B_SEQ]) & 1u))
        smk_pads_pages(th, br);
    else if (smk_route == 2u)
        smk_pads_key();
    if (smk_route && fxl_sel && ((fm1_in.buttons >> SMK_BTN_RIGHT) & 1u))
        for (c = 0; c < NTRK; c++)                      /* > held, the FX track: the tracks that follow ALL */
            smk_pad_rgb(8u + c, (song.g[G_A_OUT] >> c) & 1 ? 0u : gb_col[c], 256u);
}
#endif

static void ui_leds(void)
{
    uint8_t nl[LED_BUF] = {0}, nd[LED_BUF] = {0}, own[LED_BUF] = {0}, og[LED_BUF] = {0}, nb[LED_BUF] = {0};
    uint8_t n2[LED_BUF] = {0}, n4[LED_BUF] = {0};
    uint8_t nm[LED_BUF] = {0}, sg[LED_BUF] = {0}, sm[LED_BUF] = {0}, iv[LED_BUF] = {0};
    uint32_t k, c, g, br, beat, sc, sr = 0;
    uint32_t fam = cur_fam(), mode = settings_leds, inv = leds_inv();   /* (1.5.6: INV LO 1, INV HI 2) */
    int keys_map = keys_own();
    static uint8_t ready;
    if (idle_leds() || fm1_led_anim_on())              /* the idle animation, the power-on sweep have them (main.c */
        return;                                         /* boot_leds) */
    if (!ready) {
        led_pos_init();
        ready = 1;
    }
    if (tm_dn) {                                        /* SIMPLE, picking a DEST: its button flashes with the beat, the DEST's page lit */
        uint32_t b = TM_BTN[(tm_dn - 1u) % 3u];
        led_put(nl, panel.btn[b], (int)beat_flash());
        if ((k = tm_btn(tm_dest())) != 0xFFu && k != b)
            led_put(nl, panel.btn[k], 1);
    } else
        led_put(nl, panel.btn[FAM_BTN[fam]], 1);
    if (sgrid_on())
        led_put(nl, panel.btn[B_SEQ], 1);               /* SIMPLE: SEQ lit while the keys are the steps, */
    led_put(nb, panel.btn[B_SEQ], FELUCCA_SIMPLE && ui.sgrid == 2u);   /* .. breathing while they are PARAM */
    if ((k = arp_led()) != 2u)
        led_put(nl, panel.btn[B_ARP], FAM_BTN[fam] == B_ARP ? !k : (int)k);   /* (on ARP's page: dark flashes) */
    led_put(nl, panel.btn[B_REC], song.rec != 0u);
    k = oct_leds();
    led_put(nl, panel.btn[B_OCTDN], (int)(k & 1u));
    led_put(nl, panel.btn[B_OCTUP], (int)((k >> 1) & 1u));
    led_put(nb, panel.btn[B_OCTUP], (int)(k & OCT_BREATH));
    led_put(nb, panel.btn[B_OCTDN], (k & OCT_BREATH_DN) != 0u);
    sl_k2 = sl_k4 = sl_k8 = 0;
    c = key_leds(&br);
    g = !keys_map ? 0u : grid_on() ? grid_glow() : 0u;   /* (key_leds: the grid's map) */
    beat = sl_k8;
    sc = keys_map ? 0u : scale_leds(&sr);               /* SCALE LEDS: the scale's keys glow, the root's brighter */
    for (k = 0; k < 27u; k++) {
        uint32_t in = (sc >> k) & 1u, rt = (sr >> k) & 1u, idle = !((c >> k) & 1u);
        led_put(nm, LED_KEY0 + k, (int)((beat >> k) & 1u));
        led_put(keys_map ? own : nl, LED_KEY0 + k, (int)((c >> k) & 1u));
        led_put(keys_map ? og : nd, LED_KEY0 + k, keys_map ? (int)((g >> k) & 1u) : !sc || (mode == LEDS_INV && rt));
        led_put(nb, LED_KEY0 + k, (int)((br >> k) & 1u));
        led_put(n2, LED_KEY0 + k, (int)((sl_k2 >> k) & 1u));
        led_put(n4, LED_KEY0 + k, (int)((sl_k4 >> k) & 1u));
        if (!sc)
            continue;
        led_put(sg, LED_KEY0 + k, mode == LEDS_INV ? !in && idle : (int)in);   /* (INV: the active ones dark) */
        led_put(sm, LED_KEY0 + k, mode == LEDS_INV ? in && !rt && idle : (int)rt);
    }
    for (k = 0; k < NB; k++)
        led_put(nd, panel.btn[k], 1);
    if (song.playing || seq_counting())                 /* playing: PLAY's green, its own LED dark in every mode */
        led_clear(nd, panel.btn[B_PLAY]);
    for (c = 0; c < LED_BUF; c++) {
        if (mode == LEDS_INV) {                         /* INV: the active ones dark, the rest lit (1.5.6, #212: */
            iv[c] = (uint8_t)(nd[c] & ~nl[c]);          /* INV LO / HI: at the steady mid level, below) */
            nl[c] = inv ? 0u : iv[c];
        }
        nd[c] = mode == LEDS_DIM || mode == LEDS_DIM_LO ? (uint8_t)(nd[c] | og[c]) : nm[c];   /* OFF, INV: no glow but */
        if (mode != LEDS_DIM && mode != LEDS_DIM_LO)    /* the grid's beats (the one level above dark there); DIM HI */
            nm[c] = inv ? iv[c] : 0u;                   /* / LO: the beats at the mid level over the glow; INV LO / HI:
                                                         * INV's lit ones there */
        nd[c] |= sg[c];                                 /* SCALE LEDS: in every mode (INV: inverted above) */
        nm[c] |= sm[c];
        nm[c] &= (uint8_t)~(nb[c] | own[c]);
        nl[c] |= own[c];
        nl[c] &= (uint8_t)~nb[c];                       /* breathing: neither lit (INV's idle) nor the glow */
        nd[c] &= (uint8_t)~nb[c];
    }
#if BOARD_SMK37
    if (song.playing || (seq_counting() && cin_pos < click_beat_len() / 4u))   /* (no green LED: PLAY itself) */
        led_put(nl, panel.btn[B_PLAY], 1);
    smk_leds(nl, nb, nm, og, sg);
#else
    if (song.playing || (seq_counting() && cin_pos < click_beat_len() / 4u))   /* counting in: green on each beat */
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    fm1_led_dim_level(mode == LEDS_DIM_LO || inv == 1u);   /* (INV LO: the darker mid level, ~8 %; HI ~12.5 %) */
    for (c = 0; c < FM1_NCOL; c++) {
        fm1_led_dim[c] = nd[c];
        fm1_led_breath[c] = nb[c];
        fm1_led_mid[c] = nm[c];
        fm1_led_k2[c] = n2[c];
        fm1_led_k4[c] = n4[c];
    }
    for (c = 0; c < FM1_NCOL; c++)
        fm1_led[c] = nl[c];
#endif
}

/* ---------------------------------------------------------- input --- */
/* Predictable hardware response (#23): each decoded detent is one value step; a fast turn keeps its full signed
 * detent count. MENU > KNOB ACCEL ON (#52, OFF by default) multiplies a fast turn of a wide value (range > 32, not a
 * list of names; the FX and GLO layers' knobs too, #126) by 2..4, by up to 8 over a range above 64. The main loop
 * reads the knobs many times a frame (main.c), so a read holds one detent as a rule: the speed is the time per
 * detent, ACC_RATE / ms -> 25 ms x2, 16 ms x3, 12 ms x4, 10 ms x5 .. 6 ms or less x8 (a flick: 12 detents in 120 ms
 * move a -100..100 FX macro ~50). Only the longer of this read's and the previous read's time counts, and only while
 * the turn goes on (both under ACC_GAP ms) in one direction: a slow turn, the first two detents of a turn, a single
 * quick detent (a bounce) and a reversal are one step per detent, and the sign is always the detents'.
 * ui.enc_t[role]: bits 0..23 the ms of its last read, bit 24 its direction (+1), 25..31 its ms per detent (127 slow) */
#if BOARD_SMK37
#define ACC_GAP 100u                                    /* (under 127: it marks a new turn) */
#else
#define ACC_GAP 40u
#endif
#define ACC_RATE 50u
static int32_t accel(uint32_t role, int32_t s, int32_t range)
{
    uint32_t now = fm1_ms & 0xFFFFFFu, st = ui.enc_t[role], up = s > 0, pi = st >> 25, a, i, m = 1;
    if ((!FELUCCA_SIMPLE && !(ui_prefs & PREF_ACCEL)) || range <= 32 || !s)
        return s;
    a = (uint32_t)(s < 0 ? -s : s);
    i = ((now - st) & 0xFFFFFFu) / a;                   /* ms per detent of this read */
    if (!st || ((st >> 24) & 1u) != up || i >= ACC_GAP)
        i = 127u;                                       /* a new turn, or reversed */
    else if (pi < ACC_GAP) {
        /* SIMPLE, always on: slow is one value a detent (fine), fast whips round: 1 + (cap - 1) * t^2, t the speed from 40 ms
         * a detent (0) to 4 ms (1); cap 24 over a wide range, 6 over a narrow one */
        uint32_t sl = i > pi ? i : pi ? pi : 1u;
#if BOARD_SMK37                                         /* (the Elite's bigger knobs are turned slower, with fewer clicks) */
        m = sl >= 70u ? 1u : sl >= 40u ? 2u : sl >= 20u ? (range > 64 ? 5u : 3u) : (range > 64 ? 12u : 5u);
#else
        m = sl >= 28u ? 1u : sl >= 11u ? (range > 64 ? 3u : 2u) : (range > 64 ? 8u : 4u);   /* slow / medium / fast */
#endif
    }
    ui.enc_t[role] = now | up << 24 | (i ? i : 1u) << 25;
    return s * (int32_t)m;
}

/* MIXER page: KNOB 1 LEVEL, 2 PAN, 3 REV send, 4 MUTE of the selected track (right = ON, left = OFF: the
 * track itself is ALGORITHM's, on every page). Pattern length stays on SEQ. */
static void tracks_edit(uint32_t slot, int32_t steps)
{
    uint32_t tk = cur_page()->id[slot & 3u], id = tk & MIX_PAN ? P_PAN : P_LEVEL;   /* (the MIX pages: track id[k]) */
    track_t *t;
    int16_t *vp;
    const param_desc_t *d;
    tk &= ~MIX_PAN;
    if (tk >= NTRK)
        return;
    t = &trk[tk];
    vp = &t->p[id];
    d = &TP[id];
    sm_turn(vp);                                        /* (smooth.c) */
    *vp = (int16_t)clamp(*vp + accel(EN_K1 + slot, steps, d->max - d->min), d->min, d->max);
    motion_capture(t, (uint32_t)(vp - t->p), *vp);
    return;
    switch (slot) {
    case 3:
        t->p[P_MUTE] = (int16_t)(steps > 0);
        return;
    case 0:
        vp = &t->p[P_LEVEL];
        d = &TP[P_LEVEL];
        break;
    case 2:
        vp = &t->p[P_REV];
        d = &TP[P_REV];
        break;
    default:
        vp = &t->p[P_PAN];
        d = &TP[P_PAN];
        break;
    }
    *vp = (int16_t)clamp(*vp + accel(EN_K1 + slot, steps, d->max - d->min), d->min, d->max);
    motion_capture(t, (uint32_t)(vp - t->p), *vp);
}

/* SEQ > STEP's piano roll (not the DRUM grid, whose white keys stay its steps): where step recording writes */
static int roll_on(void)
{
    return !ui.home && !ui.confirm && song.seq_mode && cur_page()->graph == GR_ROLL && !drum_track(TSEL);
}

/* SIMPLE, SAVE: pressed, the SAVE screen: a white key saves the selected track's sound in that slot of its machine
 * (16 a machine), a black key the kit (11). Tapped (let go soon, nothing saved), the LOAD screen stays: a white key
 * loads that sound into the selected track, a black key that kit, and the screen goes so the keys play it; SAVE again
 * or a page button closes it. SAVE held + OCT+: the last jam, now. The keys are silent there (song.grid 5). What was saved / loaded flashes ~1 s (gbsv 3,
 * the keys play) */
static void gbsv_done(const char *what, uint32_t n, const char *how)   /* "SOUND 3" "LOADED", flashing */
{
    char nb[4];
    str_cpy(gbsv_msg[0], what, sizeof gbsv_msg[0]);
    fmt_int(nb, (int32_t)n + 1);
    str_cpy(gbsv_msg[0] + str_len(gbsv_msg[0]), nb, sizeof gbsv_msg[0] - str_len(gbsv_msg[0]));
    str_cpy(gbsv_msg[1], how, sizeof gbsv_msg[1]);
    gbsv_t = fm1_ms | 1u;
    if (gbsv == 2u)                                      /* (loaded: the keys play it) */
        gbsv = 0;
}
static uint32_t gbsv_t0;
static uint8_t gbsv_did;
static void gbsv_buttons(uint32_t pressed, int ok)
{
    static const uint8_t PAGE_B[] = {B_FX, B_SCL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SEQ, B_ARP};
    uint32_t k, down = (fm1_in.buttons >> panel.btn[B_SAVE]) & 1u;
    if (!ok) {
        if (gbsv || gbsv_t) { gbsv = 0; gbsv_t = 0; ui.force = 1; }
        return;
    }
    if (gbsv_t && (int32_t)(fm1_ms - gbsv_t) > 1200) {   /* the flash is over (signed: gbsv_t is | 1) */
        gbsv_t = 0;
        ui.force = 1;
    }
    for (k = 0; k < NELEM(PAGE_B); k++)
        if ((gbsv || gbsv_t) && ((pressed >> panel.btn[PAGE_B[k]]) & 1u)) {
            gbsv = 0;
            gbsv_t = 0;
            ui.force = 1;
        }
    if ((pressed >> panel.btn[B_SAVE]) & 1u) {
        if (gbsv == 2u) {                                /* LOAD: SAVE closes it */
            gbsv = 0;
            gbsv_t0 = 0;
        } else {
            gbsv = 1;
            gbsv_t0 = fm1_ms | 1u;
            gbsv_did = 0;
            gbsv_t = 0;
        }
        ui.force = 1;
    }
    if (gbsv == 1u && ((pressed >> panel.btn[B_OCTUP]) & 1u)) {   /* SAVE held + OCT+: the last jam now (gb_store.c jam_poll) */
        jam_force = 1;
        gbsv_did = 1;
        mt_used = 1;                                     /* (its release: no octave) */
        str_cpy(gbsv_msg[0], "JAM", sizeof gbsv_msg[0]);
        str_cpy(gbsv_msg[1], transport_busy() ? "SAVED AT STOP" : "SAVED", sizeof gbsv_msg[1]);
        gbsv_t = fm1_ms | 1u;
        ui.force = 1;
    }
    if (gbsv == 1u && !down) {                           /* SAVE let go: a tap opens LOAD */
        gbsv = !gbsv_did && fm1_ms - gbsv_t0 < 700u ? 2u : 0u;
        ui.force = 1;
    }
}
static void gbsv_keys(uint32_t pressed)
{
    uint32_t k;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k), ld = gbsv == 2u;
        if (!((pressed >> k) & 1u))
            continue;
        if (!key_black(k) && p < 16u) {
            if (gbsv == 1u ? gbs_save_sound(p) : gbs_load_sound(p)) {
                char nm[10];                            /* "KICK 3": the pool's name */
                str_cpy(nm, GB_POOL_NAME[gb_pool(trk_mach(TSEL))], sizeof nm - 1u);
                str_cpy(nm + str_len(nm), " ", sizeof nm - str_len(nm));
                gbsv_done(nm, p, gbsv == 1u ? (transport_busy() ? "SAVED AT STOP" : "SAVED") : "LOADED");
            }
        } else if (key_black(k) && p < 11u) {
            if (gbsv == 1u ? gbk_save(p) : gbk_load(p)) {   /* (a kit: its step notes, gb_store.c) */
                gbsv_done("KIT ", p, gbsv == 1u ? (transport_busy() ? "SAVED AT STOP" : "SAVED") : "LOADED");
            }
        } else {
            continue;
        }
        if (ld)
#if BOARD_SMK37
            kb_eat |= smk_place_bit(k);                 /* (the same key once the keys are notes again) */
#else
            kb_eat |= 1u << k;                          /* (the key that loaded: no note as the screen closes) */
#endif
        gbsv_did = 1;
        ui.force = 1;
        if (!gbsv)
            break;                                       /* (loaded: the other keys play) */
    }
}
static uint32_t gbsv_leds(void)                          /* the slots in use: the machine's sounds, the kits */
{
    uint32_t k, m = 0, mach = gb_pool(trk_mach(TSEL));   /* (the slots are the machine's pool's) */
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (key_black(k) ? gbk_used(p) : p < 16u && gbs_used(mach, p))
            m |= 1u << k;
    }
    return m;
}

/* PERF (song.grid 4): a black key picks the track; the white keys 1..8 are the macros (held: they apply, knob turns on any
 * page are kept in them, let go everything returns), 9..12 the fade time, 13..16 the beat repeat (seq.c keyboard_block). The
 * keys are silent here (seq.c keyboard_block) */
static void pm_keys(uint32_t pressed)
{
    uint32_t k;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (!((pressed >> k) & 1u))
            continue;
        if (key_black(k)) {
            if (p < NTRK && !kb_octup)                  /* (OCT+ held: the track keys are the mutes, seq.c) */
                track_select(p);
        } else if (p < PM_NM) {
            pm_begin(p, k);
            ui.force = 1;
        } else if (p < PM_NM + 4u) {                    /* a fade time: stays; again for none */
            pm_fade = pm_fade == p - PM_NM + 1u ? 0u : (uint8_t)(p - PM_NM + 1u);
            ui.force = 1;
        }
    }
}
/* a macro lets go when its key does (any page); called every input pass, it also moves the fades */
static void pm_poll(void)
{
    uint32_t i, was = pm_h.n;
    for (i = pm_h.n; i > 0; i--)
        if (!((fm1_in.notes >> pm_h.key[i - 1u]) & 1u))
            pm_drop(i - 1u);
    pm_update();
    xf_poll();
    if (was && !pm_h.n && !pm_page()) {                 /* all let go: back to the macros */
        for (i = 0; i < NPAGES; i++)
            if (PAGES[i].graph == GR_PERF) {
                fxt_set(1);                             /* (SIMPLE: PERF is the FX track's) */
                ui.home = 0;
                ui.page = (uint8_t)i;
                page_entered();
                break;
            }
    }
    if (was != pm_h.n)
        ui.force = 1;
}
static uint32_t trk_keys(int playing)               /* the track keys (black 1..6): all, or those whose track is not muted */
{
    uint32_t k, m = 0;
    for (k = 0; k < 27u; k++)
        if (key_black(k) && key_place(k) < NTRK && (!playing || !trk[key_place(k)].p[P_MUTE]))
            m |= 1u << k;
    return m;
}
static uint32_t pm_leds(void)                       /* the macros with something in them, the fade time chosen, the repeats held */
{
    uint32_t k, m = trk_keys(1);                        /* (the track keys: lit while the track plays, not muted) */
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (key_black(k))
            continue;
        if (p < PM_NM ? pm_mac[p].n : p < PM_NM + 4u ? pm_fade == p - PM_NM + 1u : p < 16u && ((fm1_in.notes >> k) & 1u))
            m |= 1u << k;
    }
    return m;
}


/* REC tap on every page: arm / disarm recording on the selected track without navigating; arming while stopped
 * starts the transport too (live recording), except on STEP's piano roll (1.2, Discussion #133): there it arms step
 * recording and the transport stays stopped: the keys write the cursor step (seq_entry), PLAY then records live.
 * Armed and playing, STEP's keys record live (at the play head) instead of writing the cursor step */
static int rec_tap(void)                                /* 1: the arming changed */
{
    uint8_t bit = (uint8_t)(1u << song.sel);
    if (!ui.home && cur_page()->graph == GR_SONG && !(song.rec & bit)) {
        ui_message("[SEQ] TO RECORD");
        return 0;
    }
    song.rec ^= bit;
    ui.force = 1;                                     /* also refresh the status on MENU / ABOUT */
    if ((song.rec & bit) && !song.playing && !seq_counting() && roll_on()) {
        ui_message(ui_prefs2 & (PREF_CHORD_ADD >> 16) ? "KEYS ADD TO STEP" : "KEYS WRITE STEPS");   /* step recording:
                                                         * stopped, at the cursor (CHORD ENTRY ADD: adding) */
        return 1;
    }
    if ((song.rec & bit) && !song.playing && !seq_counting())
        transport_req = 1;
    if ((song.rec & bit) && grid_on())
        ui_message("LANE KEYS RECORD");               /* (the white keys stay the steps) */
    else if ((song.rec & bit) && !ui.home && cur_page()->graph == GR_ROLL)
        ui_message("KEYS RECORD LIVE");               /* (seq_entry pauses while armed and playing) */
    return 1;
}

/* live recording into the selected track now: the STEP page's key entry pauses meanwhile */
static int live_rec_sel(void)
{
    return ((song.rec >> song.sel) & 1u) && (song.playing || transport_req == 1u || seq_counting());
}






/* a global turned live (SIMPLE: one a lock can hold, motion.c MOTION_G): each track's base follows, so the next step
 * after a lock puts back this value, not the one from before the turn */
static void g_capture(const int16_t *vp)
{
    uint32_t id, k;
    if (!vp || vp < song.g || vp >= song.g + G_COUNT || (id = motion_gid((uint32_t)(vp - song.g))) == 0xFFu)
        return;
    for (k = 0; k < NTRK; k++)
        (void)motion_capture(&trk[k], id, *vp);
}

/* SIMPLE, the step keys: a white key toggles that step of the selected track (a note of the track's machine, seq.c
 * grid_note_of), a black key 1..4 selects the track (seq.c plays it). An empty step comes on at the press; a step that
 * is on goes when its key is let go, unless the SEQ page's knobs turned while it was held (its CHANCE, TRIG) */
static uint32_t gbs_off, gbs_kept;                       /* keys: its step goes when let go; .. turned while held: it stays */
static void gbs_step_off(step_t *st)                     /* the step (its TRIG with it: core.h gb_tc) and its locks */
{
    step_clear(st);
    (void)motion_clear_locks(TSEL, (uint32_t)(st - TSEL->step));
    sl_forget(song.sel % NTRK, (uint32_t)(st - TSEL->step));
}
static void gbs_keep(void)                               /* the step keys held stay on when let go (they were edited) */
{
    uint32_t k;
    for (k = 0; k < 27u; k++)
        if (((fm1_in.notes >> k) & 1u) && !key_black(k))
            gbs_kept |= 1u << k;
}
/* the steps held (bit p: step p), for the SEQ page's knobs */
static uint64_t gbs_held(void)
{
    uint32_t k, len = sq_len(), b;
    uint64_t m = 0;
    if (!steps_on())
        return 0;
    b = gbs_base();
    for (k = 0; k < 27u; k++) {
        uint32_t p = b + key_place(k);
        if (((fm1_in.notes >> k) & 1u) && !key_black(k) && p < len)
            m |= (uint64_t)1 << p;
    }
    return m;
}
/* SIMPLE, SEQ mode: two step keys held (one page) HINT_MS, or a knob turned with them: the slide between them (slide.c).
 * TYPE (OFF PITCH PARAM BOTH), CURVE (log .. linear .. exp), MODE (SMOOTH STEP). Both steps stay when let go */
static uint32_t sl_t0;
static uint8_t sl_open;                                  /* the menu is up (it stays till the two steps change) */
static uint8_t sl_dty;                                   /* the mode and curve kept till TYPE turns the slide on */
static int8_t sl_dcv;
#if BOARD_SMK37
/* the Elite (Blair: the pads are too far apart to keep two held): the menu stays up once open, on the pair it opened
 * with, till a step pad, SEQ or another button (not PLAY, REC) is pressed or the track changes (sgrid_keys, ui_input) */
static uint8_t sl_latch, sl_la, sl_lb, sl_lt;
static void sl_unlatch(void) { if (sl_latch) { sl_latch = sl_open = 0; sl_t0 = 0; ui.force = 1; } }
#endif
static int sl_pair(uint32_t *a, uint32_t *b)
{
    uint64_t h = fxl_on() ? 0u : gbs_held();
    uint32_t i, n = 0;
    for (i = 0; h && i < NSTEP; i++)
        if ((h >> i) & 1u) {
            if (!n)
                *a = i;
            else
                *b = i;
            n++;
        }
#if BOARD_SMK37
    if (n == 2u)
        return 1;
    if (sl_latch && sl_lt == song.sel && !fxl_on() && steps_on() &&
        !(h & ~((uint64_t)1 << sl_la | (uint64_t)1 << sl_lb))) {
        *a = sl_la;                                     /* (latched: its pair, held or not) */
        *b = sl_lb;
        return 1;
    }
    if (sl_lt != song.sel || fxl_on() || !steps_on())
        sl_latch = 0;                                   /* (another pad down: it stays latched, sgrid_keys closes it) */
#endif
    return n == 2u;
}
static int sl_pop(void)
{
    uint32_t a, b;
    if (!sl_pair(&a, &b)) {
        sl_t0 = 0;
        sl_open = 0;
        return 0;
    }
    if (!sl_t0)
        sl_t0 = fm1_ms | 1u;
    if ((int32_t)(fm1_ms - sl_t0) >= (int32_t)HINT_MS)
        sl_open = 1;
    if (sl_open)
        gbs_keep();
#if BOARD_SMK37
    if (sl_open && !sl_latch) {
        sl_latch = 1;
        sl_la = (uint8_t)a;
        sl_lb = (uint8_t)b;
        sl_lt = (uint8_t)song.sel;
    }
#endif
    return sl_open;
}
static int sl_knob(uint32_t k, int32_t s)
{
    uint32_t a, b, tk = song.sel % NTRK, on, ty, st;
    int32_t cv;
    if (!sl_pair(&a, &b))
        return 0;
    sl_open = 1;                                         /* (a turn opens it at once) */
    gbs_keep();
#if BOARD_SMK37
    if (!sl_latch) {
        sl_latch = 1;
        sl_la = (uint8_t)a;
        sl_lb = (uint8_t)b;
        sl_lt = (uint8_t)song.sel;
    }
#endif
    on = slide[tk][a].to == b + 1u;
    ty = on ? slide[tk][a].ty & 3u : 0u;
    st = on ? slide[tk][a].ty & SL_STEP : sl_dty;
    cv = on ? slide[tk][a].curve : sl_dcv;
    if (k == 0u)
        ty = (uint32_t)clamp((int32_t)ty + (s > 0 ? 1 : -1), 0, 3);
    else if (k == 1u)
        cv = clamp(cv + accel(EN_K1 + k, s, 127), -64, 63);
    else if (k == 2u)
        st = s > 0 ? SL_STEP : 0u;
    else
        return 1;
    sl_dty = (uint8_t)st;
    sl_dcv = (int8_t)cv;
    if (ty)
        sl_set(tk, a, b, ty | st, cv);
    else if (on)
        slide[tk][a].to = 0;
    ui.force = 1;
    return 1;
}
static void sl_view(char *title, uint32_t n, char lab[][8], char val[][12], int16_t *ratio)
{
    static const char *const TY[4] = {"OFF", "PITCH", "PARAM", "BOTH"};
    uint32_t a = 0, b = 0, tk = song.sel % NTRK, on, ty, st, l;
    int32_t cv;
    (void)n;
    if (!sl_pair(&a, &b))
        return;
    on = slide[tk][a].to == b + 1u;
    ty = on ? slide[tk][a].ty & 3u : 0u;
    st = on ? slide[tk][a].ty & SL_STEP : sl_dty;
    cv = on ? slide[tk][a].curve : sl_dcv;
    str_cpy(title, "SLIDE ", 12);
    fmt_int(title + 6, (int32_t)a + 1);
    l = str_len(title);
    title[l] = '>';
    fmt_int(title + l + 1u, (int32_t)b + 1);
    str_cpy(lab[0], "TYPE", 8);
    str_cpy(val[0], TY[ty], 12);
    ratio[0] = (int16_t)(ty * 1000u / 3u);
    str_cpy(lab[1], "CURVE", 8);
    if (cv)
        fmt_int(val[1], cv);
    else
        str_cpy(val[1], "LINEAR", 12);
    ratio[1] = (int16_t)((cv + 64) * 1000 / 127);
    str_cpy(lab[2], "MODE", 8);
    str_cpy(val[2], st ? "STEP" : "SMOOTH", 12);
    ratio[2] = (int16_t)(st ? 1000 : 0);
}
/* SIMPLE, SEQ mode: hold a step + SAVE = copy it (its notes, CHANCE, TRIG, locks); hold an empty one (it came on at the
 * press) + SAVE = paste over it. Not saved, any track (the locks' ids as they were) */
#define CLIP_LK 16u
static struct { uint8_t full, nl, lid[CLIP_LK]; int8_t lv[CLIP_LK]; step_t st; } clip;   /* (st: its TRIG too) */
static int clip_key(uint32_t *kp)                        /* the one step key held: its key, 1 */
{
    uint32_t k, n = 0, len = (uint32_t)TSEL->p[P_SLEN];
    if (!steps_on() || fxl_on())
        return 0;
    for (k = 0; k < 27u; k++)
        if (((fm1_in.notes >> k) & 1u) && !key_black(k) && gbs_base() + key_place(k) < len) {
            *kp = k;
            n++;
        }
    return n == 1u;
}
static int clip_paste_ready(void)                        /* an empty step held (now on) and something copied */
{
    uint32_t k;
    return clip.full && clip_key(&k) && !(((gbs_off | gbs_kept) >> k) & 1u);   /* (kept: pasted, or edited) */
}
static int clip_save(void)                               /* SAVE pressed: 1 = it copied or pasted (no SAVE screen) */
{
    uint32_t k, p, i, place;
    track_t *t = TSEL;
    if (!clip_key(&k))
        return 0;
    p = gbs_base() + key_place(k);
    place = trk_index(t) << 6 | p;
    if ((gbs_off >> k) & 1u) {                          /* a step that was on: copy */
        clip.st = t->step[p];
        clip.nl = 0;
        for (i = 0; i < motion.count && clip.nl < CLIP_LK; i++)
            if (motion.event[i].place == place && (motion.event[i].param & MOTION_LOCK)) {
                clip.lid[clip.nl] = (uint8_t)(motion.event[i].param & ~MOTION_LOCK);
                clip.lv[clip.nl++] = motion.event[i].value;
            }
        clip.full = 1;
        gbs_keep();                                     /* (it stays when let go) */
        ui_message("TRIG COPIED");
    } else if (clip.full) {                             /* an empty one: paste */
        (void)motion_clear_locks(t, p);
        t->step[p] = clip.st;
        for (i = 0; i < clip.nl; i++)
            (void)motion_set_lock(t, p, clip.lid[i], clip.lv[i]);
        gbs_keep();
        ui_message("TRIG PASTED");
    } else {
        ui_message("NOTHING COPIED");
    }
    ui.force = 1;
    return 1;
}
static void sgrid_release(void)                          /* every input pass: the keys let go */
{
    uint32_t k, up = (gbs_off | gbs_kept) & ~fm1_in.notes;
    for (k = 0; k < 27u; k++)
        if ((up >> k) & 1u && ((gbs_off & ~gbs_kept) >> k) & 1u) {
            if (fxl_on()) {
                fxl.trig &= ~((uint64_t)1 << (gbs_base() + key_place(k)));
                fxl.lk[gbs_base() + key_place(k)] = 0;
                fxl_refresh();
            } else {
                gbs_step_off(&TSEL->step[gbs_base() + key_place(k)]);
            }
            ui.force = 1;
        }
    gbs_off &= ~up;
    gbs_kept &= ~up;
}
/* SIMPLE, PARAM (song.grid 6): what seq.c par_key needs, every input pass: the chosen knob's id and range, SEQ held */
static void par_poll(void)
{
    uint32_t id = par_on() ? lock_pid(&PAGES[par_pg % NPAGES], par_k) : 0xFFu;
    kb_seqdn = (uint8_t)(par_on() && ((fm1_in.buttons >> panel.btn[B_SEQ]) & 1u));
    if (id == P_E7 || id >= MOTION_N)                   /* (ALL's knobs: the FX lane's locks only) */
        id = 0xFFu;                                     /* (MACH: a machine wants its starting sound, machine_defaults) */
    if (id != 0xFFu) {
        const param_desc_t *d = id < P_COUNT ? track_desc(TSEL, id) : motion_desc(TSEL, id);
        int16_t lo = (int16_t)clamp(d->min, -64, 127), hi = (int16_t)clamp(d->max, -64, 127);   /* (what a lock holds) */
        if (par_id != id || par_lo != lo || par_hi != hi) {
            par_id = 0xFFu;                             /* (the audio ISR never sees a half-changed knob) */
            par_lo = lo;
            par_hi = hi;
        }
    }
    par_id = (uint8_t)id;
    {   /* the knob PARAM sets goes back to the sound's own value when PARAM ends (or moves to another knob / track):
         * the keys' values were for playing, not to keep (Blair: a cutoff left dull) */
        static uint8_t pv_id = 0xFFu, pv_t;
        static int16_t pv_v;
        if (id != pv_id || (id != 0xFFu && pv_t != song.sel)) {
            if (pv_id != 0xFFu) {
                track_t *t = &trk[pv_t % NTRK];
                uint32_t tk = pv_t % NTRK;
                if ((motion_base_valid >> tk) & 1u)
                    motion_base[tk][pv_id] = pv_v;      /* (playing: the sound's own) */
                *motion_vp(t, pv_id) = pv_v;
                ui.force = 1;
            }
            pv_id = (uint8_t)id;
            pv_t = (uint8_t)song.sel;
            if (id != 0xFFu)
                pv_v = motion_base_value(TSEL, id);
        }
    }
}
/* SIMPLE, SEQ held (not under a dialog, SAVE or PERF): + a knob = PARAM for that knob, + a white key = LOCKS (its release
 * is then no tap) */
static int seq_dn(void)                                 /* SEQ held, or picking (hint_poll) */
{
    return FELUCCA_SIMPLE && !ui.confirm && !gbsv_keys_on() && !pm_page() && !pm_down() &&
           (seq_pick || ((fm1_in.buttons >> panel.btn[B_SEQ]) & 1u));
}
static void seq_white(uint32_t notes)
{
    uint32_t k;
    if (!seq_dn())
        return;
    for (k = 0; k < 27u; k++)
        if (((notes >> k) & 1u) && !key_black(k)) {
            layer_kill();
            seq_pick = 0;
            seq_used = 1;
            if (ui.sgrid != 3u) {
                ui.sgrid = 3;                           /* (the key then plays as a LOCKS key, this same pass) */
                ui.force = 1;
            }
            return;
        }
}
static int seq_knob(uint32_t k)
{
    uint32_t id;
    if (!seq_dn())
        return 0;
    layer_kill();
    seq_used = 1;
    id = !ui.home && lock_page_ok(ui.page) ? lock_pid(cur_page(), k) : 0xFFu;
    if (id == 0xFFu || id == P_E7 || id >= MOTION_N)    /* (a knob PARAM can't take: the turn does nothing) */
        return 1;
    par_k = (uint8_t)k;
    par_pg = ui.page;
    seq_pick = 0;
    ui.sgrid = 2;
    ui.force = 1;
    return 1;
}
/* .. its black keys: the track (as SEQ's), SEQ held: black keys 1..4 pick the knob (SEQ's release is then no tap) */
static void par_keys(uint32_t pressed)
{
    uint32_t k;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (!((pressed >> k) & 1u) || !key_black(k))
            continue;
        if (kb_seqdn) {
            layer_kill();
            if (p < 4u)
                par_k = (uint8_t)p;
            ui.force = 1;
        } else if (p < NTRK && !kb_octup) {
            track_select(p);
        }
    }
}
/* .. its keys' LEDs: the key of the knob's value, the selected track's key; SEQ held: the knob's key (black 1..4) */
static uint32_t par_leds(void)
{
    uint32_t k, m = 0, pos = 0xFFu;
    if (par_id != 0xFFu && par_hi > par_lo) {
        int32_t v = *motion_vp(TSEL, par_id);
        pos = (uint32_t)clamp(((v - par_lo) * 15 + (par_hi - par_lo) / 2) / (par_hi - par_lo), 0, 15);
    }
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (key_black(k) ? p == (kb_seqdn ? par_k : song.sel) : p == pos)
            m |= 1u << k;
    }
    return m;
}
/* SIMPLE, SEQ mode: a page key (black 8..11) held HINT_MS snaps LEN to the end of its page (shorter: the steps after it
 * stay, only unplayed); held + OCT- deletes it and the pages after it (gbs_page_del) */
static struct { uint32_t t0; uint8_t k; } gpk;
static int gbs_page_held(void)                           /* the page key held (its page), -1 none */
{
    uint32_t k;
    if (!steps_on())
        return -1;
    for (k = 0; k < 27u; k++)
        if (((fm1_in.notes >> k) & 1u) && key_black(k) && key_place(k) >= GBS_PG)
            return (int)(key_place(k) - GBS_PG);
    return -1;
}
static void gbs_page_poll(void)                          /* every input pass */
{
    track_t *t = TSEL;
    int16_t *lp = sq_lenp();
    if (!gpk.t0)
        return;
    if (!((fm1_in.notes >> gpk.k) & 1u) || !steps_on()) {
        gpk.t0 = 0;
        return;
    }
    if ((int32_t)(fm1_ms - gpk.t0) >= (int32_t)HINT_MS) {
        int16_t was = *lp;
        char m[8] = "LEN ";
        gpk.t0 = 0;
        *lp = (int16_t)((key_place(gpk.k) - GBS_PG + 1u) * 16u);
        pm_record(t, lp, was);
        fmt_int(m + 4, *lp);
        ui_message(m);
        ui.force = 1;
    }
}
static void gbs_page_del(uint32_t pg)                    /* page pg and the ones after it: their steps, locks gone */
{
    track_t *t = TSEL;
    uint32_t i;
    int16_t *lp = sq_lenp(), was = *lp;
    gpk.t0 = 0;
    if (!pg) {
        ui_message("PAGE 1 STAYS");
        return;
    }
    for (i = pg * 16u; i < NSTEP; i++) {
        if (fxl_on()) {                                 /* (the FX lane's: trig and locks) */
            fxl.trig &= ~((uint64_t)1 << i);
            fxl.lk[i] = 0;
        } else {
            gbs_step_off(&t->step[i]);
        }
    }
    if (fxl_on())
        fxl_refresh();
    gbs_off = gbs_kept = 0;
    *lp = (int16_t)(pg * 16u);
    pm_record(t, lp, was);
    ui.bank = (uint8_t)(pg - 1u);
    ui_message(pg == 1u ? "PAGE 2 DELETED" : pg == 2u ? "PAGE 3 DELETED" : "PAGE 4 DELETED");
    ui.force = 1;
}
#define SMK_PG_DBL_MS 350u
#if BOARD_SMK37
static uint64_t gbs_held(void);
/* PARAM, LOCKS: steps held + one of the first white keys = the key's value (PARAM) or its locks (LOCKS) on them */
static void smk_bake(uint32_t kw)
{
    track_t *t = TSEL;
    uint64_t h = gbs_held();
    uint32_t k, p = 16u, i, j;
    if (!kw || !h)
        return;
    for (k = 0; k < 27u && p == 16u; k++)
        if (((kw >> k) & 1u) && !key_black(k))
            p = key_place(k);
    if (p >= 16u)
        return;
    if (kit_on()) {
        const kit_key_t *kk = &kit[song.sel][p];
        if (p >= KIT_KEYS)
            return;
        if (!kk->n) {
            ui_message("KEY HAS NO LOCKS");
            return;
        }
        for (i = 0; i < NSTEP; i++)
            if ((h >> i) & 1u)
                for (j = 0; j < kk->n; j++)
                    (void)motion_set_lock(t, i, kk->id[j], kk->v[j]);
        ui_message("KEY LOCKS ON STEP");
    } else if (par_on() && par_id != 0xFFu) {
        int16_t v = (int16_t)(par_lo + (int32_t)(par_hi - par_lo) * (int32_t)p / 15);
        for (i = 0; i < NSTEP; i++)
            if ((h >> i) & 1u)
                (void)motion_set_lock(t, i, par_id, v);
        ui_message("STEP LOCKED");
    } else {
        return;
    }
    gbs_keep();                                         /* (they stay when let go) */
    ui.force = 1;
}
#endif
static void sgrid_keys(uint32_t pressed)
{
    uint32_t k, len = sq_len();
#if BOARD_SMK37
    if (sl_latch && (pressed & SMK_WHITE_BITS)) {      /* the slide's menu up: a step pad closes it, the step as it was */
        gbs_kept |= pressed & SMK_WHITE_BITS;
        pressed &= ~SMK_WHITE_BITS;
        sl_unlatch();
    }
#endif
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (!((pressed >> k) & 1u))
            continue;
        if (key_black(k)) {
            if (p >= GBS_PG && !kb_octup) {             /* black keys 8..11: the page of steps shown; one */
                uint32_t pg = p - GBS_PG;                       /* past LEN adds it (LEN to its end) */
#if BOARD_SMK37
                static uint32_t pg_t;                   /* a page pad pressed twice quickly = that page and those after it gone */
                static uint8_t pg_last;
                seq_pick = 0;
                if ((fm1_in.buttons >> panel.btn[B_SEQ]) & 1u)
                    seq_eat = 1;                        /* (SEQ + a pad: SEQ's release is no tap, no picking) */
                if (pg * 16u < len && pg_t && pg_last == pg && (int32_t)(fm1_ms - pg_t) < (int32_t)SMK_PG_DBL_MS) {
                    pg_t = 0;
                    gbs_page_del(pg);
                    len = sq_len();
                    continue;
                }
                pg_t = pg * 16u < len ? fm1_ms | 1u : 0u;   /* (the press that adds a page doesn't count) */
                pg_last = (uint8_t)pg;
#endif
                if (pg * 16u >= len) {
                    int16_t *lp = sq_lenp(), was = *lp;
                    *lp = (int16_t)((pg + 1u) * 16u);
                    pm_record(TSEL, lp, was);
                    len = sq_len();
                    ui_message(pg == 1u ? "PAGE 2 ADDED" : pg == 2u ? "PAGE 3 ADDED" : "PAGE 4 ADDED");
                }
                if (pg != ui.bank) {
                    gbs_off = gbs_kept = 0;             /* (the steps held were the other page's) */
                    ui.bank = (uint8_t)pg;
                }
                gpk.k = (uint8_t)k;                     /* (held: LEN snaps to its end, gbs_page_poll) */
                gpk.t0 = fm1_ms | 1u;
                ui.force = 1;
                continue;
            }
            if (fxl_sel && p < NTRK && !kb_octup && (fm1_in.notes & key7_bit()))   /* (black key 7 held: in or out of ALL, seq.c) */
                continue;
            if (p <= NTRK && !kb_octup) {               /* (OCT+ held: the track keys are the mutes, seq.c) */
                gbs_off = gbs_kept = 0;                 /* (the steps held were the other track's) */
                fxt_set(p == NTRK);                     /* black key 7: the FX track */
                if (p < NTRK)
                    track_select(p);
                ui.force = 1;
            }
            continue;
        }
        if (fxl_on()) {                                 /* the FX lane: a trig on at press, off when let go */
            p += gbs_base();
            if (p < len) {
                if ((fxl.trig >> p) & 1u) {
                    gbs_off |= 1u << k;
                } else {
                    fxl.lk[p] = 0;
                    fxl.trig |= (uint64_t)1 << p;
                }
                ui.force = 1;
            }
            continue;
        }
        p += gbs_base();
        if (p >= len)
            continue;
        {
            step_t *st = &TSEL->step[p];
            if ((st->time == ST_NOTE && st->n) || gbs_trigless(TSEL, p)) {
                gbs_off |= 1u << k;                     /* (goes when let go: sgrid_release) */
            } else if (kb_octup) {                      /* OCT+ held: a trigless lock step (hold it and turn knobs) */
                gbs_step_off(st);
                st->time = ST_LOCK;
                mt_used = 1;                            /* (OCT+ was used: no setup values, no octave) */
                ui.force = 1;
            } else {
                gbs_step_off(st);
                st->time = ST_NOTE;
                st->n = (uint8_t)grid_chord(TSEL, st->note);
                st->vel = 100;
                if (seq_fill)                           /* FILL MODE (PLAY held): a FILL trig */
                    st->acc = (uint8_t)(GB_TC0 + GB_TC_FILL);
            }
        }
        cursor_set((int32_t)p);
    }
}

/* SIMPLE, the SEQ page: KNOB 1 LEN (1..64), 2 SPEED (x1/4 .. x4: DIV 1/4 .. 1/64), 3 CHANCE: the track's, or with
 * steps held their own (TRK: none, the track's), 4 TRIG: the held steps' (core.h gb_tc) */
static void gbseq_knob(uint32_t slot, int32_t steps)
{
    track_t *t = TSEL;
    uint64_t held = gbs_held();
    uint32_t p;
    int16_t was;
    if (fxl_sel) {                                       /* the FX track: its lane's LEN only */
        if (slot == 0u)
            fxl.len = (int16_t)clamp((int32_t)fxl_len() + (steps > 0 ? 1 : -1), 1, (int32_t)FXN);
        ui.force = 1;
        return;
    }
    if (slot >= 2u && held) {                            /* the held steps' own: they stay when let go */
        gbs_keep();
        for (p = 0; p < NSTEP; p++) {
            step_t *s = &t->step[p];
            if (!((held >> p) & 1u))
                continue;
            if (slot == 2u) {
                int32_t c = clamp(gb_own(s) + accel(EN_K1 + slot, steps, 101), -1, 100);
                s->probability = (uint8_t)(c < 0 ? 0 : c == 0 ? 101 : c);
            } else {
                int32_t g = clamp((int32_t)gb_trig(s) + accel(EN_K1 + slot, steps, (int32_t)GB_NTC), 0, (int32_t)GB_NTC);
                s->acc = (uint8_t)(g ? GB_TC0 + (uint32_t)g : 0u);
            }
        }
        ui.force = 1;
        return;
    }
    if (slot == 3u) {
        ui_message("HOLD A STEP");
        return;
    }
    if (slot == 0u) {
        was = t->p[P_SLEN];
        t->p[P_SLEN] = (int16_t)clamp(was + (steps > 0 ? 1 : -1), 1, NSTEP);
        pm_record(t, &t->p[P_SLEN], was);
    } else if (slot == 1u) {
        was = t->p[P_SDIV];
        t->p[P_SDIV] = GB_SPEED[clamp((int32_t)gb_speed(was) + (steps > 0 ? 1 : -1), 0, 4)];
        pm_record(t, &t->p[P_SDIV], was);
    } else {
        was = t->p[P_APROB];
        t->p[P_APROB] = (int16_t)clamp((was > 100 ? 100 : was) + accel(EN_K1 + slot, steps, 100), 0, 100);
        pm_record(t, &t->p[P_APROB], was);
    }
    ui.force = 1;
}

/* ------------------------------------------------- parameter locks --- */
/* 1.1 (Discussions #75, #53): on SEQ > STEP, hold a step and turn KNOB 1..4: the step gets a lock of the parameter
 * that knob edits on the sound page shown last (ui.plk_src: HOME's four, ENV, LFO, FX, EDIT 1 / 2, OP ENV, ..; the
 * cards show those four while a step is held, a locked value bright, the sound's own DIM). The step held: on the
 * DRUM grid its white keys (several at once: each gets the lock; a press on a hit takes it away only when let go,
 * and not at all when it was held for a lock), on the roll the step being entered (its note keys held). [EDIT]
 * tapped meanwhile clears the held steps' locks (EDIT alone still clears the step, its locks with it). Not while a
 * song plays (STOP TO EDIT). A lock is a motion record (motion.c): AUTOMATION's PLAY plays it, CLEAR clears it */
static uint64_t lock_held(void)
{
    const track_t *t = TSEL;
    uint32_t k, len = (uint32_t)t->p[P_SLEN], keys = fm1_in.notes & ~kb_layer, b;
    uint64_t m = 0;
    if (steps_on()) {
        if (ui.home || !keys || !lock_page_ok(ui.page))
            return 0;
        ui.plk_src = (uint8_t)(ui.page + 1u);           /* (the page shown: lock_id) */
        if (fxl_on())
            len = fxl_len();                            /* (the FX lane's) */
        b = gbs_base();
        for (k = 0; k < 27u; k++)
            if (((keys >> k) & 1u) && !key_black(k) && b + key_place(k) < len)
                m |= (uint64_t)1 << (b + key_place(k));
        return m;
    }
    if (ui.home || ui.confirm || !song.seq_mode || cur_page()->graph != GR_ROLL ||
        !keys || detail_on())                           /* (DETAIL: its knobs are the step's own fields, sd_turn) */
        return 0;
    if (!grid_on())                                     /* the roll: the step being entered */
        return ui.entry_open && !live_rec_sel() && ui.cursor < len ? (uint64_t)1 << ui.cursor : 0u;
    for (k = 0; k < 27u; k++)
        if (((keys >> k) & 1u) && !key_black(k) && ui.bank * 16u + key_place(k) < len)
            m |= (uint64_t)1 << (ui.bank * 16u + key_place(k));
    return m;
}


/* KNOB k turned s with the steps `held` held: each gets (or changes) its lock of lock_id(k), from its lock or the
 * sound's own value */
/* the FX lane's steps `held`: KNOB k's lock, the master's knobs only (from the lock, or the knob's own value) */
static void fxl_turn(uint32_t k, int32_t s, uint64_t held)
{
    uint32_t id = lock_id(k), j, i;
    const param_desc_t *d;
    if (id == 0xFFu || id < P_COUNT) {                 /* (a track's knob, or one that switches: RATE WAVE DEST) */
        ui_message(id == 0xFFu && cur_page()->fxt ? "AMT LOCKS ONLY" : "FX: MASTER ONLY");
        return;
    }
    j = id - P_COUNT;
    d = &GP[fxl_g(j)];
    s = accel(EN_K1 + k, s, d->max - d->min);
    for (i = 0; i < FXN; i++) {
        int32_t v;
        if (!((held >> i) & 1u))
            continue;
        v = (fxl.lk[i] >> j) & 1u ? *fxl_vp(i, j) : song.g[fxl_g(j)];
        *fxl_vp(i, j) = (int8_t)param_turn(d, v, s);
        fxl.lk[i] |= 1u << j;
        fxl.trig |= (uint64_t)1 << i;
    }
}
static void lock_turn(uint32_t k, int32_t s, uint64_t held)
{
    track_t *t = TSEL;
    uint32_t id = lock_id(k), i;
    const param_desc_t *d;
    if (fxl_on()) {
        fxl_turn(k, s, held);
        return;
    }
    if (id == 0xFFu)
        return;                                         /* (an empty card: nothing to lock) */
    ui.plk_rm &= ~held;                                 /* (held for a lock: its hit stays) */
    d = id < P_COUNT ? track_desc(t, id) : motion_desc(t, id);   /* (SIMPLE: a global, motion.c) */
    s = accel(EN_K1 + k, s, d->fmt == F_ENUM ? 0 : d->max - d->min);
    motion_undo_take(t, 0x100u | k);                    /* (1.1.5: SAVE held takes the locks back) */
    for (i = 0; i < NSTEP; i++) {
        int16_t v;
        if (!((held >> i) & 1u))
            continue;
        if (!motion_lock_get(t, i, id, &v))
            v = motion_base_value(t, id);
        if (motion_set_lock(t, i, id, (int16_t)param_turn(d, v, s)) == 2)
            break;                                      /* (full: ui_notices says so) */
    }
    motion_undo_done(t);
}

/* SIMPLE, KIT (seq.c kit_*): the white keys held (their places, bit p) */
static uint32_t kit_held(void)
{
#if BOARD_SMK37
    uint32_t k, m = 0, keys = (smk_route == 3u ? fm1_in.kw : fm1_in.notes) & ~kb_layer;
#else
    uint32_t k, m = 0, keys = fm1_in.notes & ~kb_layer;
#endif
    if (!kit_on())
        return 0;
    for (k = 0; k < 27u; k++)
        if (((keys >> k) & 1u) && !key_black(k) && key_place(k) < KIT_KEYS)
            m |= 1u << key_place(k);
    return m;
}
/* KNOB k turned s with the KIT keys `held` held: each key's lock of the page's knob changes (a new one starts from what
 * sounds; KIT_N a key), and sounds at once. 0: the knob locks nothing here (it edits as ever) */
static int kit_turn(uint32_t k, int32_t s, uint32_t held)
{
    track_t *t = TSEL;
    uint32_t tk = song.sel, id = lock_page_ok(ui.page) ? lock_pid(cur_page(), k) : 0xFFu, p, i;
    const param_desc_t *d;
    if (id == 0xFFu || id >= MOTION_N)
        return 0;
    d = id < P_COUNT ? track_desc(t, id) : motion_desc(t, id);
    s = accel(EN_K1 + k, s, d->fmt == F_ENUM ? 0 : d->max - d->min);
    for (p = 0; p < 16u; p++) {
        kit_key_t *kk = &kit[tk][p];
        if (!((held >> p) & 1u))
            continue;
        for (i = 0; i < kk->n && kk->id[i] != id; i++)
            ;
        if (i == kk->n) {
            if (kk->n == KIT_N) {
                ui_message("KEY LOCKS FULL");
                continue;
            }
            kk->id[kk->n] = (uint8_t)id;
            kk->v[kk->n++] = kit_cur[tk] == p + 1u ? *motion_vp(t, id) : motion_base_value(t, id);
        }
        kk->v[i] = (int16_t)param_turn(d, kk->v[i], s);
        if (kit_cur[tk] == p + 1u) {
            sm_turn(motion_vp(t, id));                  /* (smooth.c: heard at the turn's pace) */
            kit_apply(t, p);
        }                            /* (sounding: the new value now) */
    }
    return 1;
}
/* LOCKS: what knob vp's dial shows: a key held, its lock (1: inverted) or the sound's own; else the sound's own (a key's
 * lock may sound) */
static int kit_shown(int16_t *vp, int16_t *cur)
{
    uint32_t id, held = kit_held(), p = 0, i;
    if (vp >= TSEL->p && vp < TSEL->p + P_COUNT)
        id = (uint32_t)(vp - TSEL->p);
    else if (vp >= song.g && vp < song.g + G_COUNT && motion_gid((uint32_t)(vp - song.g)) != 0xFFu)
        id = motion_gid((uint32_t)(vp - song.g));
    else
        return 0;
    if (held) {
        const kit_key_t *kk;
        while (!((held >> p) & 1u))
            p++;
        kk = &kit[song.sel][p];
        for (i = 0; i < kk->n; i++)
            if (kk->id[i] == id) {
                *cur = kk->v[i];
                return 1;
            }
    }
    (void)kit_base(TSEL, id, cur);
    return 0;
}
/* LOCKS: a black key 1..6 picks the track */
static void kit_keys(uint32_t pressed)
{
    uint32_t k;
    for (k = 0; k < 27u; k++)
        if (((pressed >> k) & 1u) && key_black(k) && key_place(k) < NTRK && !kb_octup)
            track_select(key_place(k));
}
/* .. its LEDs: the white keys that hold locks, the selected track's black key */
static uint32_t kit_leds(void)
{
    uint32_t k, m = 0, p;
    for (k = 0; k < 27u; k++) {
        p = key_place(k);
        if (key_black(k) ? p == song.sel : p < KIT_KEYS && kit[song.sel][p].n)
            m |= 1u << k;
    }
    return m;
}

/* SIMPLE, ACID (seq.c acid; SEQ held + OCT+, or OCT+ tapped in SEQ mode): a white key picks its stage (the STAGE
 * page; held HINT_MS: its SLIDE pop-up, acid_pop), black 1..6 the track, black 8 9 the pages STAGE, ACID */
static uint32_t acid_t0;                                 /* a stage key went down (fm1_ms | 1; 0 none held) */
static void acid_keys(uint32_t pressed)
{
    uint32_t k;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k);
        if (!((pressed >> k) & 1u))
            continue;
        if (!key_black(k)) {
            if (p < ACID_N) {
                acid_sel[song.sel % NTRK] = (uint8_t)p;
                acid_t0 = fm1_ms | 1u;
                if (ui.home || cur_page()->graph != GR_ACID || acid_pg(cur_page()) != 0u)
                    acid_page(0);
                ui.force = 1;
            }
        } else if (p >= GBS_PG && p < GBS_PG + 2u) {
            acid_page(p - GBS_PG);
        } else if (p < NTRK && !kb_octup) {
            track_select(p);
        }
    }
}
/* .. the stage keys held (bit p) */
static uint32_t acid_held(void)
{
    uint32_t k, m = 0;
    if (!acid_kon())
        return 0;
    for (k = 0; k < 27u; k++)
        if (((fm1_in.notes >> k) & 1u) && !key_black(k) && key_place(k) < ACID_N)
            m |= 1u << key_place(k);
    return m;
}
/* .. their LEDs: the stages up to LEN that play a note lit, the one playing flips, the one picked breathes; the track,
 * the page shown (black 8..11) */
static uint32_t acid_leds(uint32_t *br)
{
    const acid_t *a = acid_of(song.sel);
    uint32_t k, m = 0, tk = song.sel % NTRK, ph = song.playing && a->play && acid_rt[tk].go == 2u ? acid_rt[tk].st : 0xFFu;
    uint32_t pg = !ui.home && cur_page()->graph == GR_ACID ? acid_pg(cur_page()) : 0xFFu;
    for (k = 0; k < 27u; k++) {
        uint32_t p = key_place(k), on;
        if (!key_black(k)) {
            on = p < a->stages && a->st[p].gate != AG_MUTE;
            on ^= (uint32_t)(p == ph);
            if (br && p == acid_sel[tk] && p != ph) {
                *br |= 1u << k;
                on = 0;
            }
        } else if (p >= GBS_PG && p < GBS_PG + 2u) {
            on = p - GBS_PG == pg;
        } else {
            on = p == song.sel;
        }
        m |= on << k;
    }
    return m;
}
/* .. a stage key held HINT_MS: its SLIDE pop-up (ui_gb.c), KNOB 1 SLIDE on / off, KNOB 2 its TIME */
static int acid_pop(void)
{
    if (!acid_held())
        acid_t0 = 0;
    return acid_t0 && (int32_t)(fm1_ms - acid_t0) >= (int32_t)HINT_MS;
}
/* .. the knobs of its pages (ui.c acid_pg): STAGE  PITCH PULSE GATE OCT, ACID  LEN DIR SPD GATE */
static void acid_knob(uint32_t slot, int32_t steps)
{
    track_t *t = TSEL;
    acid_t *a = acid_of(song.sel);
    acid_st_t *s = &a->st[acid_sel[song.sel % NTRK] % ACID_N];
    int32_t d = steps > 0 ? 1 : -1;
    if (acid_pop()) {
        if (slot == 0u)
            s->flags = (uint8_t)(d > 0 ? s->flags | AF_SLIDE : s->flags & ~AF_SLIDE);
        else if (slot == 1u)
            s->stime = (uint8_t)clamp((int32_t)(s->stime ? s->stime : 40u) + accel(EN_K1 + slot, steps, 126), 1, 127);
        else
            return;
    } else switch (acid_pg(cur_page()) * 4u + slot) {
    case 0: s->pitch = (uint8_t)clamp((int32_t)s->pitch + d, 0, 12); break;
    case 1: s->pulses = (uint8_t)clamp((int32_t)s->pulses + d, 1, 8); break;
    case 2: s->gate = (uint8_t)clamp((int32_t)s->gate + d, 0, AG_N - 1); break;
    case 3: s->oct = (uint8_t)clamp((int32_t)s->oct + d, 0, 6); break;
    case 4: a->stages = (uint8_t)clamp((int32_t)a->stages + d, 1, ACID_N); break;
    case 5: a->dir = (uint8_t)clamp((int32_t)a->dir + d, 0, AD_N - 1); break;
    case 6: {
        int16_t was = t->p[P_SDIV];
        t->p[P_SDIV] = GB_SPEED[clamp((int32_t)gb_speed(was) + d, 0, 4)];
        pm_record(t, &t->p[P_SDIV], was);
        break;
    }
    case 7: a->gate = (uint8_t)clamp((int32_t)a->gate + accel(EN_K1 + slot, steps, 126), 1, 127); break;
    default: return;
    }
    ui.hot_col = (uint8_t)slot;
    ui.hot_t = 40;
    ui.force = 1;
}
/* SIMPLE: a track left in PARAM, LOCKS or ACID mode (the modes whose black keys pick tracks) brings it back when
 * picked again (black key, ALGO); KEY / SEQ are not kept (scrolling the tracks in SEQ mode stays in SEQ). A track
 * left in KEY / SEQ, picked while in PARAM / LOCKS, goes to SEQ; one not visited yet keeps the mode as it is
 * (trk_sg: 0 none, 1 plain, 3 PARAM, 4 LOCKS, 5 ACID). Each track
 * keeps its own octave too (trk_oct: song.octave swapped on the change) */
static uint8_t trk_sg[NTRK];
static int8_t trk_oct[NTRK];
static void trk_mode_poll(void)
{
    static uint8_t last = 0xFFu;
    uint8_t m;
    if (fxl_sel || last == song.sel)
        return;
    if (last < NTRK) {
        trk_sg[last] = (ui.sgrid >= 2u && ui.sgrid <= 4u) ? (uint8_t)(ui.sgrid + 1u) : 1u;
        trk_oct[last] = (int8_t)song.octave;
        song.octave = trk_oct[song.sel % NTRK];
    }
#if BOARD_SMK37
    last = song.sel;                                    /* (Elite: the mode stays as it is when the track changes; the octave is the track's) */
    (void)m;
    return;
#endif
    m = trk_sg[song.sel % NTRK];
    if (m >= 3u && m <= 5u) {
        if (ui.sgrid != m - 1u) { ui.sgrid = (uint8_t)(m - 1u); ui.force = 1; }
    } else if (m == 1u && (ui.sgrid == 2u || ui.sgrid == 3u)) {
        ui.sgrid = 1u;
        ui.force = 1;
    }
    last = song.sel;
}
/* .. SEQ mode and ACID mode are the selected track's: ACID when it plays its ACID (a track picked, OCT+ flipped) */
static void acid_follow(void)
{
    uint32_t want;
    if (fxl_sel || (ui.sgrid != 1u && ui.sgrid != 4u))
        return;
    want = acid_on(TSEL) ? 4u : 1u;
    if (ui.sgrid != want) {
        ui.sgrid = (uint8_t)want;
        ui.force = 1;
    }
    if (!ui.home && cur_page()->fam == FAM_SEQ && !page_visible(ui.page)) {   /* (the SEQ page <-> the ACID page) */
        if (want == 4u)
            acid_page(1);
        else
            open_family(FAM_SEQ);
    }
}

/* [EDIT] with the steps `held` held: their locks go */
static void lock_clear(uint64_t held)
{
    uint32_t i, n = 0;
    if (fxl_on()) {                                     /* the FX lane's held steps: their locks go (the trigs stay) */
        for (i = 0; i < FXN; i++)
            if ((held >> i) & 1u) {
                n += fxl.lk[i] != 0u;
                fxl.lk[i] = 0;
            }
        fxl_refresh();
        ui_message(n ? "LOCKS CLEARED" : "NO LOCKS");
        return;
    }
    ui.plk_rm &= ~held;
    if (!(motion_lock_steps(song.sel) & held)) {
        ui_message("NO LOCKS");
        return;
    }
    motion_undo_take(TSEL, 0);                          /* (1.1.5: SAVE held brings them back) */
    for (i = 0; i < NSTEP; i++)
        if ((held >> i) & 1u)
            n += motion_clear_locks(TSEL, i);
    motion_undo_done(TSEL);
    ui_message(n ? "LOCKS CLEARED" : "NO LOCKS");
}




/* SIMPLE: matrix slot 1 is the LFO's (the LFO page's DEST AMT), slot 2 the envelope's (ENV DEST): their SRC always so
 * (a sound of before, a lock, a macro: the DEST works as soon as it is set) */
static void msrc_fix(void)
{
    uint32_t i;
    for (i = 0; FELUCCA_SIMPLE && i < NTRK; i++) {
        if (trk[i].p[P_M1SRC] != MS_LFO)
            trk[i].p[P_M1SRC] = MS_LFO;
        if (trk[i].p[P_M2SRC] != MS_ENV)
            trk[i].p[P_M2SRC] = MS_ENV;
    }
}
/* SIMPLE: OCT- with a page button held (FX SCL ENV LFO EDIT GLO ARP; not SEQ, HOME, SAVE): its page (the one shown,
 * else the one it opens) back to the start (ui.c page_reset); the button's release opens nothing, holding on picks no
 * DEST (tm_eat). 1: done */
static int page_btn_reset(void)
{
    static const uint8_t RB[7] = {B_FX, B_SCL, B_ENV, B_LFO, B_EDIT, B_GLO, B_ARP};
    uint32_t i, f, b = 0xFFu;
    char m[24];
    for (i = 0; i < 7u && b == 0xFFu; i++)
        if ((fm1_in.buttons >> panel.btn[RB[i]]) & 1u)
            b = RB[i];
    if (b == 0xFFu || tm_dn)
        return 0;
    for (f = 0; f < FAM_COUNT && !(FAM_BTN[f] == b && page_first(f) < NPAGES && PAGES[page_first(f)].fam == f); f++)
        ;
    if (f == FAM_COUNT)
        return 0;
    if (ui.home || cur_page()->fam != f)
        open_family(f);
    ui.pg_down &= (uint16_t)~(1u << panel.btn[b]);
    layer_kill();                                       /* (its release: no tap) */
    for (i = 0; i < 3u; i++)
        if (TM_BTN[i] == b)
            tm_eat |= (uint8_t)(1u << i);
    str_cpy(m, cur_page()->title, sizeof m);
    str_cpy(m + str_len(m), page_reset() ? " RESET" : ": NOTHING", sizeof m - str_len(m));
    ui_message(m);
    return 1;
}
/* SIMPLE: the sampler's LEN as big as fits after START in track t's chunk (smp_window's sizes: 1 + v (n - 1) / 127):
 * LEN shows the window's real size, so a turn left always closes it in and START pushing it into the end shrinks it
 * (edit_param). -1: no chunk */
static int32_t smp_len_fit(const track_t *t)
{
    uint32_t sl = (uint32_t)t->p[P_E5], n, s;
    if (eng_idx(t->eng_req) != ENGI_SAMPLER || sl >= smp_n || smp_tab[sl].len < 2u)
        return -1;
    n = smp_tab[sl].len;
    s = (uint32_t)(t->p[P_E2] & 127) * (n - 1u) / 127u;
    return (int32_t)((n - s - 1u) * 127u / (n - 1u));
}
static void edit_param(uint32_t slot, int32_t steps)
{
    int16_t *vp;
    const page_t *pg = cur_page();
    const param_desc_t *d;
    int32_t v;
    if (pg->scope == SC_TRK) {
        tracks_edit(slot, steps);
        return;
    }
    if (pg->graph == GR_GBSEQ) {
        gbseq_knob(slot, steps);
        return;
    }
    if (pg->graph == GR_ACID) {
        acid_knob(slot, steps);
        return;
    }
    if (pg->graph == GR_PERF) {                          /* KNOB 1 the release fade (none .. a bar), 2 the DJ filter, 3 the comb's MIX, 4 its TUNE */
        if (slot == 0u)
            pm_rel = (uint8_t)clamp((int32_t)pm_rel + (steps > 0 ? 1 : -1), 0, 16);
        else {                                           /* macros keep these too */
            static const uint8_t GK[3] = {G_MIDI, G_SYNC, G_CRATE};
            int16_t *gp = &song.g[GK[slot - 1u]], was = *gp;
            const param_desc_t *gd = &GP[GK[slot - 1u]];
            sm_turn(gp);                                /* (smooth.c) */
            *gp = (int16_t)param_turn(gd, *gp, accel(EN_K1 + slot, steps, gd->max - gd->min));
            pm_record(TSEL, gp, was);
            g_capture(gp);
        }
        ui.force = 1;
        return;
    }
    d = page_desc(pg, slot, &vp);
    if (!d || !vp || d->max == d->min)
        return;
    if (FELUCCA_SIMPLE && kit_cur[song.sel]) {          /* LOCKS: a key's lock sounds: the knob is the sound's own */
        if (vp >= TSEL->p && vp < TSEL->p + P_COUNT)
            kit_drop(TSEL, (uint32_t)(vp - TSEL->p));
        else if (vp >= song.g && vp < song.g + G_COUNT && motion_gid((uint32_t)(vp - song.g)) != 0xFFu)
            kit_drop(TSEL, motion_gid((uint32_t)(vp - song.g)));
    }
    if (FELUCCA_SIMPLE && vp == &TSEL->p[P_E3] && smp_len_fit(TSEL) >= 0 && *vp > smp_len_fit(TSEL))
        *vp = (int16_t)smp_len_fit(TSEL);              /* (the sampler's LEN past the end: from its real size) */
    v = param_turn(d, *vp, accel(EN_K1 + slot, steps, d->fmt == F_ENUM ? 0 : d->max - d->min));
    if (FELUCCA_SIMPLE && vp == &TSEL->p[P_E3] && smp_len_fit(TSEL) >= 0 && v > smp_len_fit(TSEL))
        v = smp_len_fit(TSEL);                          /* (.. and never wound up past it) */
    {
        int16_t was = *vp;
        sm_turn(vp);                                    /* (smooth.c: the sound follows at the turn's pace) */
        *vp = (int16_t)v;
        pm_record(TSEL, vp, was);
    }
    if (FELUCCA_SIMPLE && vp == &TSEL->p[P_E2] && smp_len_fit(TSEL) >= 0 && TSEL->p[P_E3] > smp_len_fit(TSEL)) {
        TSEL->p[P_E3] = (int16_t)smp_len_fit(TSEL);    /* the sampler's START pushing the window into the end: LEN */
        motion_capture(TSEL, P_E3, TSEL->p[P_E3]);     /* shrinks with it */
    }
    if (vp == &TSEL->p[P_E7])                            /* MACH: the machine's starting sound */
        machine_defaults(TSEL);
    if (vp >= TSEL->p && vp < TSEL->p + P_COUNT)        /* (a track value: not a global on the FX page) */
        motion_capture(TSEL, (uint32_t)(vp - TSEL->p), *vp);
    else
        g_capture(vp);
}


/* OCT- / OCT+ where they answer (the dialogs, the menu, action pages): on release, and only a press
 * that began there; both down together (UPDATE MODE, main.c) is no tap. Bit 0 OCT-, bit 1 OCT+ */
static uint32_t oct_taps(uint32_t pressed, int here)
{
    static uint8_t down, chord;
    uint32_t dn = panel.btn[B_OCTDN], up = panel.btn[B_OCTUP];
    uint32_t now = ((fm1_in.buttons >> dn) & 1u) | ((fm1_in.buttons >> up) & 1u) << 1, tap;
    if (here)
        down |= (uint8_t)(((pressed >> dn) & 1u) | ((pressed >> up) & 1u) << 1);
    if (now == 3u)
        chord = 1;
    tap = down & ~now;
    down &= (uint8_t)now;
    if (chord) {
        tap = 0;
        chord = now != 0u;
    }
    return tap;
}




/* HOME / REC / SAVE: tap on release, hold 0.7 s fires once. t0 = press time | 1,
 * bit 1 = fired (or swallowed: then the release is no tap either) */
enum { BT_NONE, BT_TAP, BT_HOLD };
static uint32_t btn_hold(uint32_t *t0, uint32_t label, uint32_t now, int hold_ok)
{
    uint32_t tap;
    if ((fm1_in.buttons >> panel.btn[label]) & 1u) {
        if (!*t0)
            *t0 = (now | 1u) & ~2u;
        else if (hold_ok && !(*t0 & 2u) && now - (*t0 & ~3u) > 700u * 1000u * FM1_TICKS_PER_US) {
            *t0 |= 2u;
            return BT_HOLD;
        }
        return BT_NONE;
    }
    tap = *t0 && !(*t0 & 2u);
    *t0 = 0;
    return tap ? BT_TAP : BT_NONE;
}

static void enc_drop(void)                             /* knob turns nobody takes */
{
    uint32_t k;
    for (k = 0; k < NE; k++)
        panel_enc(k);
}

/* what the keys are (seq.c song.grid): 5 the SAVE screen's, 1 the steps, 4 PERF's macros, 6 PARAM, 7 KIT, 8 ACID, 0 notes */
static uint32_t keys_mode(void)
{
    return gbsv_keys_on() ? 5u : sgrid_on() ? 1u : pm_page() || pm_down() ? 4u : par_on() ? 6u : kit_on() ? 7u :
           acid_kon() ? 8u : 0u;
}

/* the page buttons: ui_buttons.c (included after this file) */
static void layer_arm(uint32_t pressed, uint32_t now);
static uint32_t layer_gesture(void);
static void layer_tap(uint32_t l);

/* a page button let go (they act on release; a layer's own button: layer_gesture). 1: it acted (EDIT on STEP, USER,
 * PROJECT, AUTOMATION) instead of opening a page */
#define SEQ_DBL_MS 350u                                 /* SEQ: a second tap this soon = a double tap */
static int page_tap(uint32_t b)
{
    uint32_t f;
    if (FELUCCA_SIMPLE && b == B_SEQ) {                  /* SIMPLE: a tap = KEY <-> SEQ (the page stays; PARAM, LOCKS: SEQ); */
        static uint32_t t_last;                         /* two quick taps = the SEQ page, the keys as before them */
        static uint8_t was;
        if (seq_eat) {                                  /* (the tap that cancelled picking) */
            seq_eat = 0;
            return 1;
        }
        if (pm_page()) {                                /* PERF: back to the track's page, the steps on */
            t_last = 0;
            ui.sgrid = 1;
            fxt_set(0);                                 /* (PERF is the FX track's) */
            ui.force = 1;
            return 1;
        }
        if (t_last && (int32_t)(fm1_ms - t_last) < (int32_t)SEQ_DBL_MS) {   /* (signed: t_last is | 1) */
            t_last = 0;
            ui.sgrid = was;
            if (was == 4u)                              /* (the first tap took it off its ACID: it never left) */
                acid_of(song.sel)->play = 1;
            ui.fam_last[FAM_SEQ] = 0;
            ui.home = 0;
            open_family(FAM_SEQ);
            acid_follow();
        } else {
            t_last = fm1_ms | 1u;
            was = ui.sgrid;
            if (ui.sgrid == 4u)                         /* ACID mode to KEY: the track goes back to its steps (the stages stay) */
                acid_of(song.sel)->play = 0;
            ui.sgrid = (uint8_t)(ui.sgrid == 1u || ui.sgrid == 4u ? 0u : 1u);   /* (SEQ: ACID when the track */
            acid_follow();                              /* .. plays it) */
        }
        ui.force = 1;
        return 1;
    }
    if (FELUCCA_SIMPLE && b == FAM_BTN[FAM_FX] && !fxl_sel) {   /* a track's FX tapped twice: the FX track's DELAY (back */
        static uint32_t t_fx;                           /* on a track: its SENDS again, fxt_set's side_page) */
        if (t_fx && (int32_t)(fm1_ms - t_fx) < (int32_t)SEQ_DBL_MS && !ui.home && cur_page()->fam == FAM_FX) {
            t_fx = 0;
            fxt_set(1);                                 /* (SENDS isn't the FX track's: its first FX page, DELAY) */
            fxt_visit = 1;
            ui.fam_last[FAM_FX] = ui.page;
            ui.force = 1;
            return 0;
        }
        t_fx = fm1_ms | 1u;
    }
    for (f = FAM_HOME + 1u; f < FAM_COUNT; f++)        /* (GLO SEQ SAVE ..: HOME is ui_input's, home_tap) */
        if (FAM_BTN[f] == b && b != B_HOME) {
            if (FELUCCA_SIMPLE && f != FAM_SAVE && (!page_visible(page_first(f)) ||
                (fxl_sel && fxt_visit && (f == FAM_EDIT || f == FAM_ENV || f == FAM_FLT || f == FAM_LFO)))) {   /* the other side's button: */
                uint32_t to = !fxl_sel;
                fxt_set(to);                            /* .. GLO on a track = the FX track's PERF, OSC / ARP there = a track's */
                fxt_visit = (uint8_t)to;                /* (a look, not the FX track picked) */
                ui.fam_last[f] = 0;
                ui.home = 1;                            /* (its first page, not "same button again") */
            }
            open_family(f);
            return 0;
        }
    return 0;
}


/* 1.5.5 (#208): MIDI IN notes since the last frame (seq.c midi_seen): their tracks light (midi_lit), and with MENU > MIDI >
 * AUTO SELECT ON a track that is not selected becomes the selected one, but not while the selected track has had notes
 * within MF_HOLD_MS (two tracks played together, a chord across tracks: the selection stays) nor within MF_HOLD_MS of the
 * last such switch (no flicker), nor with MIDI IN SEL (every note is the selected track's), the menu or a layer up, nor
 * while the selected track is being edited (mf_busy). The lowest such track if several. 1: it switched */
#define MF_HOLD_MS 250u
/* every pass's start (the menu, NAME, SCREEN OFF too): the notes since the last pass light their tracks and are this
 * pass's (mf_seen: SCREEN WAKE +MIDI, AUTO SELECT); a pass that returns before midi_follow drops them (no AUTO SELECT
 * later from a note played in the menu, NAME or the dark) */
static void midi_take(void)
{
    uint32_t k, now = fm1_ms | 1u;
    fm1_irq_off();
    mf_seen = midi_seen;
    midi_seen = 0;
    fm1_irq_on();
    for (k = 0; k < NTRK; k++)
        if ((mf_seen >> k) & 1u)
            midi_lit_ms[k] = now;
}
/* an edit of the selected track in progress: a step held for a lock (STEP, the DRUM grid), a step being entered on the
 * roll, a grid hit waiting for its key's release, a dialog */
static int mf_busy(void)
{
    return lock_held() || (ui.entry_open && (fm1_in.notes & ~kb_layer)) || ui.plk_rm || ui.confirm;
}
static int midi_follow(void)
{
    static uint32_t sw_ms;                              /* the last switch, fm1_ms | 1 (0 none) */
    uint32_t seen = mf_seen, k, now = fm1_ms | 1u, cand, lit;
    mf_seen = 0;
    if (!seen)
        return 0;
    lit = midi_lit_ms[song.sel];                        /* (the selected track's last note: midi_take lit it now if */
                                                        /* this pass has one, and then nothing switches) */
    cand = seen & ~(1u << song.sel);
    k = 0;
    if (cand && !((seen >> song.sel) & 1u) && (ui_rec_prefs & (PREF_MIDI_FOLLOW >> 8)) && song.g[G_ROUTE] != ROUTE_SEL &&
        !mf_busy() && (!lit || now - lit >= MF_HOLD_MS) &&
        (!sw_ms || now - sw_ms >= MF_HOLD_MS)) {
        while (!((cand >> k) & 1u))
            k++;
        track_select(k);
        sw_ms = now;
        k = 1;
    } else
        k = 0;
    return (int)k;
}

/* messages of things that happened elsewhere (a load, the editor, MIDI in): after this frame's own */
static void ui_notices(void)
{
    static uint32_t midi_t, midi_last;
    if (motion_full) { motion_full = 0; ui_message("AUTOMATION FULL"); }
    if (midi_follow())                                  /* (AUTO SELECT took the track: no "MIDI IN -> Tn") */
        midi_hint = 0;
    if (midi_hint) {                                    /* MIDI notes into a track that is not selected */
        uint32_t h = midi_hint;
        midi_hint = 0;
        if (!ui.msg_t && (h != midi_last || fm1_ms - midi_t > 4000u)) {
            char b[4] = {'T', (char)('0' + h), 0, 0};
            ui_say("MIDI IN -> ", b);
            midi_last = h;
            midi_t = fm1_ms;
        }
    }
}


static void ui_input(void)
{
    uint32_t pressed = fm1_input_edges(0), notes = fm1_input_note_edges(), now = fm1_ticks(), id, b, k;
    uint32_t home, rec, save;
    uint32_t oct;
    uint32_t lytap;
    int32_t s;
    midi_take();                                        /* (MIDI IN notes: lights, SCREEN WAKE, AUTO SELECT's) */
    midi_pc_poll();                                     /* MIDI Program Change */
#if BOARD_SMK37
    /* the Elite's spare buttons as one click of a knob, so they act as that knob does everywhere (ui_input below):
     * < / > = ALGORITHM (the track), KNOB BANK / FADER BANK = PRESETS (the machine, back / on) */
    {
        static const struct { uint8_t btn, role; int8_t d; } NUDGE[4] = {
            {SMK_BTN_LEFT, EN_ALGO, -1}, {SMK_BTN_RIGHT, EN_ALGO, 1},
            {SMK_BTN_KNOB_BANK, EN_PRESET, -1}, {SMK_BTN_FADER_BANK, EN_PRESET, 1}};
        if (sl_latch && (pressed & ~(1u << panel.btn[B_PLAY] | 1u << panel.btn[B_REC]))) {
            if ((pressed >> panel.btn[B_SEQ]) & 1u)
                seq_eat = 1;                            /* (SEQ closes the slide's menu: no mode change) */
            sl_unlatch();
        }
        static uint8_t lr_sel, lr_fx;                   /* (the track before < or >: what < + > locks) */
        uint32_t lrb = 1u << SMK_BTN_LEFT | 1u << SMK_BTN_RIGHT, lrp = pressed & lrb;
        if (lrp && smk_btn_free(SMK_BTN_LEFT) && smk_btn_free(SMK_BTN_RIGHT)) {
            if ((fm1_in.buttons & lrb) == lrb) {        /* < + > = KEY LOCK on / off (the second press: no track change) */
                pressed &= ~lrb;
                if (fxl_sel != lr_fx)
                    smk_enc_nudge(panel.enc[EN_ALGO], (lrp >> SMK_BTN_LEFT & 1u ? -1 : 1) * panel.dir[EN_ALGO]);
                else if (song.sel != lr_sel && lrp != lrb)
                    track_select(lr_sel);               /* (the first press's change undone) */
                if (lrp == lrb)
                    lr_sel = (uint8_t)song.sel, lr_fx = (uint8_t)fxl_sel;
                if (kb_lock) {
                    kb_lock = 0;
                    ui_message("KEYS UNLOCKED");
                } else if (lr_fx) {
                    ui_message("PICK A TRACK");
                } else {
                    static char m[24] = "KEYS LOCKED TRACK 1";
                    m[18] = (char)('1' + lr_sel % NTRK);
                    kb_lock_oct = (int8_t)song.octave;
                    kb_lock = (uint8_t)(lr_sel % NTRK + 1u);
                    ui_message(m);
                }
                ui.force = 1;
            } else {
                lr_sel = (uint8_t)song.sel;
                lr_fx = (uint8_t)fxl_sel;
            }
        }
        for (k = 0; k < 4u; k++)
            if (((pressed >> NUDGE[k].btn) & 1u) && smk_btn_free(NUDGE[k].btn))
                smk_enc_nudge(panel.enc[NUDGE[k].role], NUDGE[k].d * panel.dir[NUDGE[k].role]);
    }
    if (kb_lock)                                        /* (KEY LOCK: the locked track's octave, OCT there or kept) */
        kb_lock_oct = (int8_t)((kb_lock - 1u) == song.sel % NTRK ? song.octave : trk_oct[(kb_lock - 1u) % NTRK]);
#endif
    fx_usb_fixed = (ui_prefs & PREF_USB_FIXED) != 0u;   /* (MENU > USB LEVEL: fx.c, audio.c) */
    scope_mix = (ui_prefs2 & (PREF_SCOPE_MIX >> 16)) != 0u;   /* (MENU > SCOPE: fx.c, audio.c) */
    follow_poll();                                      /* (1.6, #242: SEQ's roll follows the play position) */
    if (scr_input(pressed, notes))                      /* MENU > SCREEN OFF: dark, or the wake gesture: swallowed */
        return;                                         /* (before the buttons' timers: no tap or hold after it) */
    pressed = tm_poll(pressed);                         /* SIMPLE: LFO held, touch modulation */
    fill_poll();                                        /* .. PLAY held, FILL MODE */
    if (FELUCCA_SIMPLE)
        cla_poll(pressed);                              /* .. OCT- held, CLEAR ALL? */
    hint_poll();                                        /* .. what a held button does */
    if (mom.n && !mom_down()) {                         /* MOMENTARY: LFO let go (or the menu, a layer ..): back */
        mom_restore();
        ui_message(FELUCCA_SIMPLE ? "REVERTED" : "BACK");
    }
    if (!FELUCCA_SIMPLE && mom.n && ((pressed >> panel.btn[MOM_KEEP]) & 1u)) {   /* (SIMPLE: no KEEP) */   /* .. OCT+ with LFO held (SIMPLE: OCT- with OCT+): kept */
        mom.n = 0;
        pressed &= ~(1u << panel.btn[MOM_KEEP]);
        ui_message("KEPT");
    }
    home = btn_hold(&ui.home_t0, B_HOME, now, 1);
    rec = btn_hold(&ui.rec_t0, B_REC, now, 0);          /* (a tap; held, the REC layer: ui_layer.c) */
    if (FELUCCA_SIMPLE) {                               /* SIMPLE: hold REC = the track's QUANTIZE on / off (no tap then) */
        static uint32_t rq_t0;
        if (!((fm1_in.buttons >> panel.btn[B_REC]) & 1u))
            rq_t0 = 0;
        else if (((pressed >> panel.btn[B_REC]) & 1u))
            rq_t0 = fm1_ms | 1u;
        else if (rq_t0 && (int32_t)(fm1_ms - rq_t0) >= (int32_t)HINT_MS && !ui.confirm) {
            rq_t0 = 0;
            layer_kill();
            TSEL->p[P_SQNT] = (int16_t)!TSEL->p[P_SQNT];
            ui_message(TSEL->p[P_SQNT] ? "QUANTIZE ON" : "QUANTIZE OFF");
        }
    }
    save = btn_hold(&ui.save_t0, B_SAVE, now, !ui.confirm);
    layer_arm(pressed, now);
    if (((pressed >> panel.btn[B_REC]) & 1u) && ui.ly == LAYER_REC)
        ui.rec_t0 |= 2u;                                /* (REC is a page button: its tap is layer_tap's) */
    oct = oct_taps(pressed, ui.confirm != 0);
    lytap = layer_gesture();
#if BOARD_SMK37
    (void)smk_key_edges();                              /* (the Elite: SEQ + pad 6 is LOCKS, not SEQ + a white key) */
    smk_seq_pads = (uint8_t)(!ui.confirm && !gbsv_keys_on() && !pm_page() && !pm_down());
#else
    seq_white(notes);
#endif
    par_poll();
    song.grid = (uint8_t)keys_mode();                 /* (a dialog: the keys play again) */
    if (rec == BT_TAP && !ui.confirm)
        rec_tap();
    (void)save;
    if (FELUCCA_SIMPLE && ((pressed >> panel.btn[B_SAVE]) & 1u) && !ui.confirm && clip_save())
        pressed &= ~(1u << panel.btn[B_SAVE]);         /* (a step held: SAVE copies / pastes it) */
    gbsv_buttons(pressed, !ui.confirm);   /* SIMPLE: SAVE is the sounds' and kits' screen */
    if (ui.confirm) {                                   /* OCT- cancels, OCT+ does it; nothing else reacts */
        if (oct & 2u) {
            uint32_t kind = ui.confirm;
            ui.confirm = 0;
            ui.force = 1;
            if (kind == CF_CLEAR_MOTION) {
                track_t *t = &trk[ui.confirm_trk % NTRK];
                { load_begin(t, UNDO_PAT); motion_clear(t); load_end(t); ui_message("AUTOMATION CLEARED"); }
            } else if (kind == CF_INIT_SOUND) {
                { set_engine(TSEL->eng_req); ui_message("SOUND INIT"); }
            } else if (kind == CF_CLEAN_SOUND) {
                { clean_engine(); ui_message("CLEAN INIT"); }
            } else {
                track_t *t = &trk[ui.confirm_trk % NTRK];
                load_begin(t, UNDO_PAT);
                track_defaults_steps(t);
                load_end(t);
                t->nheld = 0;                           /* and the latched arp chord */
                t->arp_phys = 0;
                if (kind == CF_CLEAR_TRK) {
                    char b[12] = "1 CLEARED";
                    b[0] = (char)('1' + ui.confirm_trk);
                    ui_say("TRACK ", b);
                } else {
                    ui_message("PATTERN CLEARED");
                }
            }
        } else if (oct & 1u) {
            ui.confirm = 0;
            ui.force = 1;
        }
        ui.pg_down = 0;
        enc_drop();
        return;
    }
    if (lytap)                                          /* a layer's button acts on release (held: the layer; SEQ's */
        layer_tap(lytap);                               /* on every page since 1.2, its tap the SEQ pages) */
    if (home == BT_TAP)                                 /* HOME acts on release: a hold opens the menu */
        home_tap();
    cursor_fix();                                       /* LEN may have changed (knob, editor, load) */
    for (id = 0; id < FM1_NBTN; id++) {
        if (!((pressed >> id) & 1u))
            continue;
        b = panel_btn_of(id);
        switch (b) {
        case B_PLAY:
            if (FELUCCA_SIMPLE && song.playing && !seq_counting()) {   /* SIMPLE: stops when let go; held: FILL (fill_poll) */
                fill_arm = 1;
                fill_t0 = fm1_ms;
                break;
            }
            if (FELUCCA_SIMPLE && stop_ms && (int32_t)(fm1_ms - stop_ms) < (int32_t)PANIC_MS &&
                !song.playing && !seq_counting()) {    /* a double tap: STOP, then every sound off (hung notes) */
                stop_ms = 0;
                panic_req = PANIC_ALL;
                ui_message("ALL SOUND OFF");
                break;
            }
            stop_ms = 0;
            if (song.playing || seq_counting())   /* (a count-in: PLAY stops it) */
                transport_req = 2;
            else
                transport_req = 1;
            break;
        case B_SEQ:
            if (FELUCCA_SIMPLE && seq_pick) {           /* picking: SEQ again cancels (its release no toggle) */
                seq_pick = 0;
                seq_eat = 1;
                ui.force = 1;
            }
            break;
        case B_REC:                                     /* tap: above; held, its layer (ui_layer.c) */
        case B_SAVE:
        case B_FX:                                      /* the layers' buttons: ui_layer.c */
        case B_GLO:
        case B_SCL:
        case B_EDIT:
        case B_ENV:
        case B_HOME:
            break;
        case B_OCTDN:
        case B_OCTUP: {
            if (FELUCCA_SIMPLE && b == B_OCTUP && gbsv_keys_on())
                break;                                   /* (the SAVE screen's: gbsv_buttons) */
            if (FELUCCA_SIMPLE && b == B_OCTUP && seq_dn() && !fxl_sel) {   /* SEQ held / picking + OCT+: ACID mode, */
                layer_kill();                           /* .. the track playing its ACID, the stage's page */
                seq_pick = 0;
                seq_used = 1;
                ui.sgrid = 4;
                acid_of(song.sel)->play = 1;
                acid_page(0);
                mt_used = 1;                            /* (its release: no flip back) */
                break;
            }
            if (FELUCCA_SIMPLE && b == B_OCTUP && cla_st == 2u) {   /* CLEAR ALL? asked: OCT+ = yes */
                cla_clear(1);
                cla_st = 3;
                break;
            }
            if (b == B_OCTDN)
                cla_oct = (int8_t)song.octave;
#if BOARD_SMK37
            if (b == B_OCTDN && smk_route == 2u && ((fm1_in.vpads >> 8) & 0x3Fu)) {   /* a trig pad held: its track's sound */
                uint32_t hk = 0;                         /* back to the machine's starting sound (as a track key + OCT- in SEQ) */
                while (!((fm1_in.vpads >> (8u + hk)) & 1u))
                    hk++;
                apply_preset_to(&trk[hk], trk_machine(&trk[hk])->preset);
                machine_defaults(&trk[hk]);
                lastc[hk] = 0;
                ui_message("SOUND RESET");
                ui.force = 1;
                break;
            }
#endif
            if (FELUCCA_SIMPLE && b == B_OCTDN && page_btn_reset())   /* a page button held: its page back to the start */
                break;
            if (FELUCCA_SIMPLE && b == B_OCTDN && pm_h.n == 1u) {   /* a macro key held (alone): OCT- empties it */
                pm_clear();
                ui_message("MACRO CLEARED");
                break;
            }
            if (FELUCCA_SIMPLE && b == B_OCTDN && kit_held()) {   /* KIT keys held: OCT- empties them */
                uint32_t h = kit_held(), p;
                for (p = 0; p < 16u; p++)
                    if ((h >> p) & 1u) {
                        if (kit_cur[song.sel] == p + 1u)
                            kit_undo(TSEL);
                        kit[song.sel][p].n = 0;
                    }
                ui_message("KEY LOCKS CLEARED");
                break;
            }
            if (FELUCCA_SIMPLE && b == B_OCTDN && acid_kon()) {   /* ACID: stages held, OCT- = them back to the */
                uint32_t h = acid_held(), p;                     /* .. start; alone (let go) the track's ACID cleared */
                acid_t *a = acid_of(song.sel);
                if (h) {
                    acid_t d;
                    acid_reset(&d);
                    for (p = 0; p < ACID_N; p++)
                        if ((h >> p) & 1u)
                            a->st[p] = d.st[p];
                    ui_message("STAGE RESET");
                    ui.force = 1;
                } else {
                    cla_st = 1;
                }
                break;
            }
            if (FELUCCA_SIMPLE && b == B_OCTUP && !sgrid_on())
                break;                                   /* SIMPLE: OCT+ is a tap (the octave, on release) or a hold (the setup values) */
            if (FELUCCA_SIMPLE && steps_on()) {          /* the step keys: OCT- clears the track's steps, OCT- + OCT+ every track's */
                uint32_t other = b == B_OCTDN ? B_OCTUP : B_OCTDN, a, i2, all = (fm1_in.buttons >> panel.btn[other]) & 1u;
                if (b == B_OCTDN && !fxl_on()) {        /* a track key held (black 1..6): its sound back to its */
                    uint32_t k2, hk = NTRK;             /* machine's starting sound (the steps, mix, SEQ, ARP stay) */
                    for (k2 = 0; k2 < 27u; k2++)
                        if (((fm1_in.notes >> k2) & 1u) && key_black(k2) && key_place(k2) < NTRK)
                            hk = key_place(k2);
                    if (hk < NTRK) {
                        track_t *t2 = &trk[hk];
                        apply_preset_to(t2, trk_machine(t2)->preset);
                        machine_defaults(t2);
                        lastc[hk] = 0;                  /* (new steps: middle C again) */
                        ui_message("SOUND RESET");
                        ui.force = 1;
                        break;
                    }
                }
                if (b == B_OCTDN && gbs_page_held() >= 0) {   /* a page key held: OCT- deletes the page (and after) */
                    gbs_page_del((uint32_t)gbs_page_held());
                    break;
                }
                if (b == B_OCTDN && gbs_held()) {       /* steps held: OCT- clears their locks (the steps stay) */
                    gbs_keep();
                    lock_clear(gbs_held());
                    ui_message("STEP LOCKS CLEARED");
                    break;
                }
                (void)a;
                (void)i2;
                if (b == B_OCTDN && !all)
                    cla_st = 1;                         /* (let go soon: the track / FX lane cleared, cla_poll) */
                break;
            }
            uint32_t both = (1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]);
            if ((fm1_in.buttons & both) == both)
                song.octave = 0;
            else
                song.octave += b == B_OCTDN ? (song.octave > -3 ? -1 : 0) : (song.octave < 3 ? 1 : 0);
            break;
        }
        default:                                        /* page buttons (GLO SCL ENV LFO EDIT ARP): when let go */
            ui.pg_down |= (uint16_t)(1u << id);
            break;
        }
    }
    b = ui.pg_down & ~fm1_in.buttons;
    ui.pg_down &= (uint16_t)~b;
    for (id = 0; b; id++, b >>= 1)
        if (b & 1u)
            page_tap(panel_btn_of(id));
    {   /* OCT+: held 250 ms = the page's setup values (alt_mode); let go sooner = the octave up (OCT- held: neither) */
        static uint32_t ou_t0;
        static uint8_t ou_dn, ou_used;
        uint32_t dn = (fm1_in.buttons >> panel.btn[B_OCTUP]) & 1u;
        if (dn && !ou_dn) {
            ou_t0 = fm1_ms;
            ou_used = (uint8_t)((fm1_in.buttons >> panel.btn[B_OCTDN]) & 1u);
        } else if (dn && ((fm1_in.buttons >> panel.btn[B_OCTDN]) & 1u)) {
            ou_used = 1;
        }
        if (!dn && ou_dn && !ou_used && fm1_ms - ou_t0 < HINT_MS &&
            !ui.confirm && !sgrid_on() && !par_on() && !acid_kon())
            song.octave += song.octave < 3 ? 1 : 0;
        else if (FELUCCA_SIMPLE && !dn && ou_dn && !ou_used && fm1_ms - ou_t0 < HINT_MS && !ui.confirm &&
                 ((sgrid_on() && !fxl_sel) || acid_kon())) {   /* SEQ / ACID mode: OCT+ tapped = the other one */
            acid_of(song.sel)->play = (uint8_t)!acid_kon();   /* (the track plays it; the steps, the stages stay) */
            acid_follow();
        }
        kb_octup = (uint8_t)dn;                         /* (seq.c: OCT+ held + a track key = mute) */
        if (mt_used || mom.n) {
            ou_used = 1;                               /* (a mute, a temporary change: not the octave up) */
            mt_used = 0;
        }
        ou_dn = (uint8_t)dn;
        alt_mode = 0;                                   /* (SIMPLE: no second sets) */
    }
    par_poll();
#if BOARD_SMK37
    if (smk_all_say) {                                   /* > + a trig pad: in or out of ALL */
        char am[20] = "TRACK 1 ";
        uint32_t n = smk_all_say - 1u;
        smk_all_say = 0;
        am[6] = (char)('1' + n);
        str_cpy(am + 8, (song.g[G_A_OUT] >> n) & 1 ? "OUT OF ALL" : "IN ALL", sizeof am - 8u);
        ui_message(am);
        ui.force = 1;
    }
    if (smk_mode_req) {                                  /* SEQ held + pad 5..7: LOCKS ACID, the steps (PARAM: SEQ + a knob) */
        uint32_t m = smk_mode_req;
        smk_mode_req = 0;
        seq_eat = 1;                                    /* (SEQ's release: no tap) */
        seq_used = 1;
        seq_pick = 0;
        layer_kill();
        if (fxl_sel && m < 4u) {
            ui_message("TRACKS ONLY");
        } else if (m == 2u) {
            ui.sgrid = 3;
        } else if (m == 3u) {
            ui.sgrid = 4;
            acid_of(song.sel)->play = 1;
            acid_page(0);
        } else {
            if (ui.sgrid == 4u)
                acid_of(song.sel)->play = 0;            /* (back to its steps) */
            ui.sgrid = 1;
        }
        ui.force = 1;
    }
    if (smk_pad_sel) {                                   /* a trig pad tapped: go to that track */
        uint32_t n = smk_pad_sel - 1u;
        smk_pad_sel = 0;
        gbs_off = gbs_kept = 0;
        track_select(n);
        ui.force = 1;
    }
#endif
    trk_mode_poll();
    acid_follow();
    song.grid = (uint8_t)keys_mode();                 /* (seq.c: the keys are the grid's) */
    if (song.grid != 7u)                               /* (out of KIT: the keys' locks sounding go back) */
        for (k = 0; k < NTRK; k++)
            if (kit_cur[k])
                kit_undo(&trk[k]);
    pm_poll();
    sgrid_release();
    gbs_page_poll();
    gb_store_poll();
    jam_poll();
    msrc_fix();
    if (song.grid == 5u) {
        gbsv_keys(notes);
    } else if (song.grid == 4u) {
        pm_keys(notes);
    } else if (song.grid == 6u) {
        par_keys(notes);
    } else if (song.grid == 7u) {
        kit_keys(notes);
    } else if (song.grid == 8u) {
        acid_keys(notes);
    } else if (song.grid && sgrid_on()) {
        sgrid_keys(notes);
    }
#if BOARD_SMK37
    {
        uint32_t kw = smk_kw_edges();                   /* (always taken: they mustn't pile up) */
        if (smk_route == 3u) {
            sgrid_keys(notes);                          /* PARAM, LOCKS: the pads are the steps */
            smk_bake(kw);
        }
    }
#endif
    if ((s = panel_enc(EN_PRESET)) != 0 && !fxl_sel) {   /* PRESETS: the selected track's machine (FM, then the 808s; the FX track none) */
        int32_t m = clamp((int32_t)trk_mach(TSEL) + (s > 0 ? 1 : -1), 0, (int32_t)NMACH - 1);
        if ((uint32_t)m != trk_mach(TSEL))
            machine_set(TSEL, (uint32_t)m);
    }
    if ((s = panel_enc(EN_ALGO)) != 0 && FELUCCA_SIMPLE) {   /* SIMPLE: ALGORITHM picks the track (1..6) */
        gbs_off = gbs_kept = 0;                         /* (as a track key: the steps held were the other track's) */
        /* (back from the FX track: the track it came from; black key 7 and FX double tap can come from any) */
        int32_t to = fxl_sel ? (s > 0 ? (int32_t)NTRK : (int32_t)song.sel) : clamp((int32_t)song.sel + (s > 0 ? 1 : -1), 0, NTRK);
        fxt_set(to == NTRK);                            /* (past 6: the FX track) */
        if (to < NTRK)
            track_select((uint32_t)to);
        ui.force = 1;
    } else if (s) {                                     /* ALGORITHM: the selected track's volume, on every page */
        int16_t was = TSEL->p[P_LEVEL];
        sm_turn(&TSEL->p[P_LEVEL]);                     /* (smooth.c) */
        TSEL->p[P_LEVEL] = (int16_t)param_turn(&TP[P_LEVEL], was, accel(EN_ALGO, s, TP[P_LEVEL].max - TP[P_LEVEL].min));
        pm_record(TSEL, &TSEL->p[P_LEVEL], was);       /* (a macro holds it too) */
        motion_capture(TSEL, P_LEVEL, TSEL->p[P_LEVEL]);
        ui.force = 1;
    }
    if ((s = panel_enc(EN_SELECT)) != 0 && tm_dn) {     /* SIMPLE, picking a DEST: SELECT is its amount (the big dial) */
        if (tm_dest()) {
            *tm_amt() = (int16_t)clamp(*tm_amt() + accel(EN_SELECT, s, 127), -64, 63);
            tm_k = 4;                                   /* (no page knob: the pop-up up, its next turn picks) */
            tm_t = fm1_ms;
            ui.force = 1;
        }
    } else if (s && FELUCCA_SIMPLE && !fxl_on() && gbs_held()) {   /* SIMPLE, steps held + SELECT: their NUDGE */
        uint64_t h = gbs_held();
        for (k = 0; k < NSTEP; k++) {
            step_t *st = &TSEL->step[k];
            if ((h >> k) & 1u && st->time == ST_NOTE && st->n)
                step_set_nudge(st, step_nudge(st) + (s > 0 ? 1 : -1));
        }
        gbs_keep();                                     /* (they stay when let go) */
        gb_nd_t = fm1_ms | 1u;
        ui.force = 1;
    } else if (s) {                                     /* SELECT: the tempo */
        int16_t was = song.g[G_BPM];
        song.g[G_BPM] = (int16_t)clamp(song.g[G_BPM] + accel(EN_SELECT, s, 200), GP[G_BPM].min, GP[G_BPM].max);
        pm_record(TSEL, &song.g[G_BPM], was);           /* (a macro holds the tempo too) */
        ui.bpm_t = 40;                                  /* the header's BPM lights up */
    }
    for (k = 0; k < 4u; k++) {
        const page_t *pg = cur_page();
        int16_t *hv;
        uint64_t held;
        if ((s = panel_enc(EN_K1 + k)) == 0)
            continue;
        if (!ui.home && fxt_x(pg))                      /* (SIMPLE: the X, not this track's page: nothing) */
            continue;
        if (tm_dn) {                                    /* picking (LFO / ENV / FILTER) + KNOB k: its DEST, its AMT */
            tm_turn(k, s);
            continue;
        }
        if (seq_knob(k))                                /* SEQ held + KNOB k: PARAM for it */
            continue;
        if (sl_knob(k, s))                              /* two steps held: the slide's knobs */
            continue;
        if (oa_on() || (oa_used && cla_st == 2u)) {     /* OCT- held: KNOB k's automation cleared */
            if (cla_st == 2u) {                         /* (the CLEAR ALL? question: a knob turned = not that) */
                cla_st = 0;
                ui.force = 1;
            }
            oa_turn(k);
            continue;
        }
        if (!FELUCCA_SIMPLE && mom_down())              /* (LFO + a knob, MOMENTARY or not: LFO's release opens no page) */
            ui.pg_down &= (uint16_t)~(1u << panel.btn[B_LFO]);
        if (kit_held() && kit_turn(k, s, kit_held())) {   /* KIT: a key held, KNOB k sets its lock */
            ui.hot_col = (uint8_t)k;
            ui.hot_t = 40;
            continue;
        }
        if ((held = lock_held()) != 0u) {               /* a step held on STEP: KNOB k locks (parameter locks) */
            gbs_keep();                                 /* (SIMPLE: the step stays when let go) */
            lock_turn(k, s, held);
            ui.hot_col = (uint8_t)k;
            ui.hot_t = 40;
            continue;
        }
        if (mom_down() && mom_turn(k, s)) {             /* MOMENTARY: LFO held (no automation, no undo) */
            ui.hot_col = (uint8_t)k;
            ui.hot_t = 40;
            continue;
        }
        if (pg->scope == SC_TRK || page_desc(pg, k, &hv)) {   /* (not an empty column) */
            ui.hot_col = (uint8_t)k;
            ui.hot_t = 40;
        }
        edit_param(k, s);
    }
    ui_notices();
}

/* ---------------------------------------------------- panel setup --- */
/* 30 s without input: give up and keep the old table (a stuck key cannot hang the boot). A piano key cancels at
 * any time: the keys are not part of what is taught, so one works whatever the buttons' table says */
#define SETUP_IDLE_MS 30000u
#define SETUP_GIVE_UP(t0) (fm1_ms - (t0) > SETUP_IDLE_MS || fm1_in.notes != 0u)
static void setup_title(void)
{
    lcd_fill(0, 0, 240, 240, T_BG);
    {   /* the title with its icon (the menu row's), centred together; M from y 8 as before */
        const char *t = "HARDWARE CALIBRATION";
        int32_t x = (240 - (16 + 6 + text_w(&AF_M, t))) / 2;
        cv_begin(240, 24, T_BG);
        GFX_HOOK_ALIGN(0, 0, 240, 0, AL_H | AL_N(2), "calibration title centred");
        GFX_HOOK_ALIGN(0, HEAD_MY + AF_M_CAP_Y, 0, HEAD_MY + AF_M_CAP_Y + AF_M_CAP_H, AL_V | AL_PASS,
                       "header icon on its title's line");
        cv_icon_mid(x, 12, 16, ICON_X_DOCTOR, T_THEME, T_BG);
        cv_text(x + 22, HEAD_MY, &AF_M, t, T_TEXT);
        cv_blit(0, 5);
    }
    draw_text_box(0, 32, 240, &AF_S, "TEACH EACH BUTTON AND KNOB", T_MID, 1);
    lcd_fill(16, 56, 208, 1, T_LINE);
    draw_text_box(0, 206, 240, &AF_S, "ANY KEY: CANCEL", T_DIM, 1);
}
static void setup_show(const char *what, const char *name)     /* "PRESS" / "TURN RIGHT", the control */
{
    draw_text_box(0, 80, 240, &AF_S, what, T_MID, 1);
    draw_text_box(0, 100, 240, &AF_L, name, T_THEME, 1);
}
static void panel_setup(void)
{
    uint32_t i, used = 0, t0 = fm1_ms;
    const panel_t old = panel;
    setup_title();
    while (fm1_in.buttons) {                             /* wait for OCT-/OCT+ release */
        fm1_wdt_feed();
        if (SETUP_GIVE_UP(t0))
            goto timeout;
    }
    fm1_input_edges(0);
    for (i = 0; i < NB; i++) {
        uint32_t p = 0, id;
        setup_show("PRESS", B_NAME[i]);
        t0 = fm1_ms;
        while (!(p & ~used)) {
            fm1_wdt_feed();
            p |= fm1_input_edges(0);
            if (SETUP_GIVE_UP(t0))
                goto timeout;
        }
        for (id = 0; id < FM1_NBTN; id++)
            if (((p & ~used) >> id) & 1u)
                break;
        panel.btn[i] = (uint8_t)id;
        used |= 1u << id;
    }
    used = 0;
    for (i = 0; i < NE; i++) {
        uint32_t e;
        int32_t st = 0;
        setup_show("TURN RIGHT", E_NAME[i]);
        for (e = 0; e < FM1_NENC; e++)
            fm1_enc_take(e);
        t0 = fm1_ms;
        for (;;) {
            fm1_wdt_feed();
            if (SETUP_GIVE_UP(t0))
                goto timeout;
            for (e = 0; e < FM1_NENC; e++)
                if (!((used >> e) & 1u) && (st = fm1_enc_take(e)) != 0)
                    break;
            if (e < FM1_NENC)
                break;
        }
        panel.enc[i] = (uint8_t)e;
        panel.dir[i] = (int8_t)(st > 0 ? 1 : -1);
        used |= 1u << e;
        fm1_delay_ms(300);
        fm1_enc_take(e);
    }
    panel.magic = PANEL_MAGIC;
    lcd_fill(0, 0, 240, 240, T_BG);
    ui.force = 1;
    return;
timeout:
    panel = old;
    lcd_fill(0, 0, 240, 240, T_BG);
    ui.force = 1;
    ui_message("SETUP CANCELLED");
}
