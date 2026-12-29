/* FX.25 framing for the KISS TNC.  Standard 64-bit correlation tags with
 * shortened Reed-Solomon blocks (16, 32 or 64 check symbols).  Licensed
 * under the Apache License, Version 2.0. */
#ifndef FX25_H
#define FX25_H

#include <stdint.h>
#include <stdbool.h>

#define FX25_BLOCK      255
#define FX25_MAX_CHECK  64
#define FX25_MAX_DATA   239
#define FX25_EV_TAG     1
#define FX25_EV_BLOCK   2

typedef struct {
    uint64_t accum;
    uint8_t *block;         /* 255-byte RS code block, provided by caller   */
    uint8_t *syn;           /* FX25_MAX_CHECK running syndromes             */
    uint8_t  state;         /* 0 hunt, 1 data, 2 check                      */
    uint8_t  ctag;          /* 0..10 index into the standard tag table      */
    uint8_t  kdata, nroots, coffs;
    uint8_t  dlen, clen, imask;
    uint8_t  job;           /* completed block awaiting processing          */
    uint8_t  hold;          /* early prefix DCD hold, in bits               */
    uint32_t hash;
    uint16_t frame_len;
    uint16_t frame_key;
} fx25_rx_t;

typedef struct {
    fx25_rx_t *r;
    uint8_t  phase;
    uint8_t  S[FX25_MAX_CHECK];
    uint8_t  C[FX25_MAX_CHECK + 2], B[FX25_MAX_CHECK + 2];
    uint8_t  T[FX25_MAX_CHECK + 2], om[FX25_MAX_CHECK];
    uint8_t  L, m, b, k, om_i, errs;
    uint16_t p;
    uint16_t bitpos, outlen;
    uint16_t crc;
    uint8_t  started, sr, ones, obyte, nb;
} fx25_work_t;

void fx25_rx_init(fx25_rx_t *r, uint8_t *block, uint8_t *syn);
int  fx25_rx_bit(fx25_rx_t *r, uint8_t bit);
bool fx25_syn_clean(const fx25_rx_t *r);
void fx25_job_start(fx25_rx_t *r, fx25_work_t *w);
int  fx25_job_step(fx25_work_t *w);   /* 0 busy, 1 frame ready, -1 failed */
int  fx25_encode(const uint8_t *frame_fcs, uint16_t len,
                 uint8_t *out, uint16_t cap);

#endif
