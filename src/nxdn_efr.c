/* SPDX-License-Identifier: ISC
 * Copyright (C) 2026 Airhalo
 */
/* Experimental clear NXDN96 dispatch. All mutable state belongs to the receiver. */
#ifdef NXDN96_EFR
#include "dsd.h"
#include "p25p1_const.h"

enum { EFR_WAIT, EFR_HALF, EFR_FULL };
enum { EFR_DENIED = 1, EFR_BAD_FACCH };

/* Local safety interval in received frames, not a protocol timing constant. */
#define MAX_HEADER_AGE 12u

void nxdn_efr_reset(dsd_state *s)
{
    memset(&s->efr_rx, 0, sizeof s->efr_rx);
}

static void deny(nxdn_efr_state *r)
{
    r->route = EFR_WAIT;
    r->blocked = EFR_DENIED; /* A later header in this same frame cannot override a denial. */
    r->parts = 0;
}

void nxdn_efr_enter(dsd_opts *o, dsd_state *s, unsigned lich, int sacch)
{
    nxdn_efr_state *r = &s->efr_rx;
    /* Separate RF channel families, direction and polarity. */
    unsigned profile = (lich & 0x61u) | ((unsigned)s->synctype << 8);
    if (!sacch || o->frame_nxdn96 != 1 || o->frame_nxdn48 ||
        (s->synctype != 28 && s->synctype != 29)) {
        nxdn_efr_reset(s);
        return;
    }
    if (r->profile != profile) nxdn_efr_reset(s);
    r->profile = profile;
    r->eligible = 1;
    r->blocked = r->seen = 0;
    if (r->route == EFR_FULL && ++r->age >= MAX_HEADER_AGE) {
        r->route = EFR_WAIT;
    }
}

void nxdn_efr_sacch(dsd_state *s, uint8_t *bits, int good)
{
    nxdn_efr_state *r = &s->efr_rx;
    if (!r->eligible) return;
    if (good != 1) { deny(r); return; }
    unsigned ran = (unsigned)ConvertBitIntoBytes(bits + 2, 6);
    if (r->ran_valid && r->ran != ran) {
        r->route = EFR_WAIT;
        r->parts = 0;
    }
    r->ran_valid = 1;
    r->ran = ran;
    if (s->nxdn_sacch_non_superframe) {
        /* Only 18 payload bits. Never use as a complete VCALL. */
        r->parts = 0;
        unsigned type = (unsigned)ConvertBitIntoBytes(bits + 8, 8);
        if (type == 1 || type == 3 || type == 7 || type == 8 || type == 0x11)
            deny(r);
        return;
    }
    unsigned part = 3u - (unsigned)ConvertBitIntoBytes(bits, 2);
    if (!part) r->parts = 0;
    if (part == r->parts) ++r->parts;
    else r->parts = 0;
}

/* Called only from the CRC gates of FACCH1 and a full SACCH superframe. */
void nxdn_efr_control(dsd_state *s, uint8_t *bits, unsigned n, int good)
{
    nxdn_efr_state *r = &s->efr_rx;
    if (!r->eligible || r->blocked == EFR_DENIED) return;
    if (!r->ran_valid || good != 1 || !bits || (n != 72 && n != 80)) {
        deny(r);
        if (n == 80 && good == 0 && !r->seen && r->ran_valid)
            r->blocked = EFR_BAD_FACCH;
        return;
    }
    for (unsigned i = 0; i < n; ++i)
        if (bits[i] > 1) { deny(r); return; }
    unsigned type = (unsigned)ConvertBitIntoBytes(bits, 8);
    /* VCALL_IV updates an established DES/AES call without changing its vocoder. */
    if (type == 3 && r->route == EFR_HALF &&
        (s->nxdn_cipher_type == 2 || s->nxdn_cipher_type == 3))
        return;
    if (type != 1) {
        switch (type & 63u) {
        case 1: case 3: case 4: case 5: case 7: case 8: case 9:
        case 0x11: case 0x21:
            deny(r);
        }
        return;
    }
    unsigned vco = (unsigned)ConvertBitIntoBytes(bits + 19, 5);
    unsigned src = (unsigned)ConvertBitIntoBytes(bits + 24, 16);
    unsigned dst = (unsigned)ConvertBitIntoBytes(bits + 40, 16);
    unsigned cipher = (unsigned)ConvertBitIntoBytes(bits + 56, 2);
    /* A second, independently CRC-checked FACCH1 can still confirm
     * legacy encrypted EHR. Keep clear EFR blocked for this frame. */
    if (r->blocked == EFR_BAD_FACCH) {
        if (n != 80 || cipher < 2 || (vco & 15u) != 2) return;
        r->blocked = 0;
    }
    int same = r->option == vco && r->src == src && r->dst == dst;
    if (r->seen && !same) { deny(r); return; }
    if (!same && n == 80) r->parts = 0;
    r->seen = 1;
    r->option = vco;
    r->src = src;
    r->dst = dst;
    r->age = 0;

    /* Confirmed half-rate calls keep the existing AMBE path and its policy. */
    if ((vco & 15u) == 2 || (vco & 15u) == 0) {
        r->route = EFR_HALF;
        return;
    }
    /* TS 1-A 6.5.13. Only the duplex bit may vary. */
    if ((vco != 0x03 && vco != 0x13) || cipher) {
        deny(r);
        return;
    }
    if (!same || r->route != EFR_FULL)
        mbe_initMbeParms(&r->current, &r->previous, &r->enhanced);
    r->route = EFR_FULL;
}

static int audible(const dsd_opts *o, const dsd_state *s)
{
    if (!o->slot1_on || o->reverse_mute) return 0;
    if (s->tg_hold) return s->tg_hold == s->nxdn_last_tg;
    for (unsigned i = 0; i < s->group_tally; ++i)
        if (s->group_array[i].groupNumber == s->nxdn_last_tg)
            return strcmp(s->group_array[i].groupMode, "B") != 0;
    return !o->trunk_use_allow_list;
}

/* One 144-bit VCH per selected half. Reuse DSD's IMBE interleave tables. */
static void decode_half(dsd_opts *o, dsd_state *s, const uint8_t *dibits)
{
    nxdn_efr_state *r = &s->efr_rx;
    char frame[8][23] = {{0}}, bits[88], status[128] = {0};
    float audio[160];
    for (unsigned j = 0; j < 72; ++j) {
        frame[iW[j]][iX[j]] = dibits[j] >> 1;
        frame[iY[j]][iZ[j]] = dibits[j] & 1;
    }
    mbe_processImbe7200x4400Framef(audio, &s->errs, &s->errs2, status, frame,
                                   bits, &r->current, &r->previous, &r->enhanced,
                                   o->uvquality);
    s->debug_audio_errors += s->errs2;
    snprintf(s->err_str, sizeof s->err_str, "%.*s", (int)sizeof s->err_str - 1, status);
    if (!audible(o, s)) return;
    memcpy(s->audio_out_temp_buf, audio, sizeof audio);
    int ms = o->audio_out == 1 && !o->floating_point;
    if (ms) processAudio(o, s);
    if (o->wav_out_f) {
        if (!o->static_wav_file) writeSynthesizedVoice(o, s);
        else if (!ms) writeSynthesizedVoiceMS(o, s);
        /* For MS playback the static WAV is written by the player itself. */
    }
    if (ms) playSynthesizedVoiceMS(o, s);
    else if (o->audio_out == 1) {
        memcpy(s->f_l, audio, sizeof audio);
        playSynthesizedVoiceFM(o, s);
    }
}

/* Zero delegates to the original receiver. One consumes or withholds this frame. */
int nxdn_efr_handle(dsd_opts *o, dsd_state *s, unsigned mask, const uint8_t *dbuf)
{
    nxdn_efr_state *r = &s->efr_rx;
    if (!r->eligible || r->route == EFR_HALF) return 0;
    if (r->blocked || r->route != EFR_FULL) return 1;
    if (!mask || mask > 3 || !dbuf || o->uvquality < 1 || o->uvquality > 64 ||
        s->nxdn_cipher_type || s->dmr_encL || s->forced_alg_id ||
        s->nxdn_last_ran != r->ran || s->nxdn_last_rid != r->src ||
        s->nxdn_last_tg != r->dst || o->dmr_stereo || o->dmr_mono) {
        deny(r);
        return 1;
    }
    for (unsigned h = 0; h < 2; ++h) {
        if (!(mask & (1u << h))) continue;
        for (unsigned j = 0; j < 72; ++j)
            if (dbuf[38 + 72*h + j] > 3) { deny(r); return 1; }
    }
    s->last_vc_sync_time = time(NULL);
    if (o->payload) fprintf(stderr, " EFR(clear) mask=%u ", mask);
    for (unsigned h = 0; h < 2; ++h)
        if (mask & (1u << h)) decode_half(o, s, dbuf + 38 + 72*h);
    return 1;
}
#endif
