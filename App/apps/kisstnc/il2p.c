/* IL2P framing for the KISS TNC.  See il2p.h and the IL2P specification
 * draft v0.6.  Licensed under the Apache License, Version 2.0. */
#include <string.h>
#include "il2p.h"
#ifdef IL2P_DEBUG
#include <stdio.h>
#endif

/* ---- GF(256), polynomial 0x11D, alpha = 2 (powers 0..254) ---- */
static const uint8_t gf_exp[512] = {
    0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1d, 0x3a, 0x74, 0xe8, 0xcd, 0x87, 0x13, 0x26,
    0x4c, 0x98, 0x2d, 0x5a, 0xb4, 0x75, 0xea, 0xc9, 0x8f, 0x03, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0,
    0x9d, 0x27, 0x4e, 0x9c, 0x25, 0x4a, 0x94, 0x35, 0x6a, 0xd4, 0xb5, 0x77, 0xee, 0xc1, 0x9f, 0x23,
    0x46, 0x8c, 0x05, 0x0a, 0x14, 0x28, 0x50, 0xa0, 0x5d, 0xba, 0x69, 0xd2, 0xb9, 0x6f, 0xde, 0xa1,
    0x5f, 0xbe, 0x61, 0xc2, 0x99, 0x2f, 0x5e, 0xbc, 0x65, 0xca, 0x89, 0x0f, 0x1e, 0x3c, 0x78, 0xf0,
    0xfd, 0xe7, 0xd3, 0xbb, 0x6b, 0xd6, 0xb1, 0x7f, 0xfe, 0xe1, 0xdf, 0xa3, 0x5b, 0xb6, 0x71, 0xe2,
    0xd9, 0xaf, 0x43, 0x86, 0x11, 0x22, 0x44, 0x88, 0x0d, 0x1a, 0x34, 0x68, 0xd0, 0xbd, 0x67, 0xce,
    0x81, 0x1f, 0x3e, 0x7c, 0xf8, 0xed, 0xc7, 0x93, 0x3b, 0x76, 0xec, 0xc5, 0x97, 0x33, 0x66, 0xcc,
    0x85, 0x17, 0x2e, 0x5c, 0xb8, 0x6d, 0xda, 0xa9, 0x4f, 0x9e, 0x21, 0x42, 0x84, 0x15, 0x2a, 0x54,
    0xa8, 0x4d, 0x9a, 0x29, 0x52, 0xa4, 0x55, 0xaa, 0x49, 0x92, 0x39, 0x72, 0xe4, 0xd5, 0xb7, 0x73,
    0xe6, 0xd1, 0xbf, 0x63, 0xc6, 0x91, 0x3f, 0x7e, 0xfc, 0xe5, 0xd7, 0xb3, 0x7b, 0xf6, 0xf1, 0xff,
    0xe3, 0xdb, 0xab, 0x4b, 0x96, 0x31, 0x62, 0xc4, 0x95, 0x37, 0x6e, 0xdc, 0xa5, 0x57, 0xae, 0x41,
    0x82, 0x19, 0x32, 0x64, 0xc8, 0x8d, 0x07, 0x0e, 0x1c, 0x38, 0x70, 0xe0, 0xdd, 0xa7, 0x53, 0xa6,
    0x51, 0xa2, 0x59, 0xb2, 0x79, 0xf2, 0xf9, 0xef, 0xc3, 0x9b, 0x2b, 0x56, 0xac, 0x45, 0x8a, 0x09,
    0x12, 0x24, 0x48, 0x90, 0x3d, 0x7a, 0xf4, 0xf5, 0xf7, 0xf3, 0xfb, 0xeb, 0xcb, 0x8b, 0x0b, 0x16,
    0x2c, 0x58, 0xb0, 0x7d, 0xfa, 0xe9, 0xcf, 0x83, 0x1b, 0x36, 0x6c, 0xd8, 0xad, 0x47, 0x8e, 0x01,
    0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1d, 0x3a, 0x74, 0xe8, 0xcd, 0x87, 0x13, 0x26, 0x4c,
    0x98, 0x2d, 0x5a, 0xb4, 0x75, 0xea, 0xc9, 0x8f, 0x03, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0, 0x9d,
    0x27, 0x4e, 0x9c, 0x25, 0x4a, 0x94, 0x35, 0x6a, 0xd4, 0xb5, 0x77, 0xee, 0xc1, 0x9f, 0x23, 0x46,
    0x8c, 0x05, 0x0a, 0x14, 0x28, 0x50, 0xa0, 0x5d, 0xba, 0x69, 0xd2, 0xb9, 0x6f, 0xde, 0xa1, 0x5f,
    0xbe, 0x61, 0xc2, 0x99, 0x2f, 0x5e, 0xbc, 0x65, 0xca, 0x89, 0x0f, 0x1e, 0x3c, 0x78, 0xf0, 0xfd,
    0xe7, 0xd3, 0xbb, 0x6b, 0xd6, 0xb1, 0x7f, 0xfe, 0xe1, 0xdf, 0xa3, 0x5b, 0xb6, 0x71, 0xe2, 0xd9,
    0xaf, 0x43, 0x86, 0x11, 0x22, 0x44, 0x88, 0x0d, 0x1a, 0x34, 0x68, 0xd0, 0xbd, 0x67, 0xce, 0x81,
    0x1f, 0x3e, 0x7c, 0xf8, 0xed, 0xc7, 0x93, 0x3b, 0x76, 0xec, 0xc5, 0x97, 0x33, 0x66, 0xcc, 0x85,
    0x17, 0x2e, 0x5c, 0xb8, 0x6d, 0xda, 0xa9, 0x4f, 0x9e, 0x21, 0x42, 0x84, 0x15, 0x2a, 0x54, 0xa8,
    0x4d, 0x9a, 0x29, 0x52, 0xa4, 0x55, 0xaa, 0x49, 0x92, 0x39, 0x72, 0xe4, 0xd5, 0xb7, 0x73, 0xe6,
    0xd1, 0xbf, 0x63, 0xc6, 0x91, 0x3f, 0x7e, 0xfc, 0xe5, 0xd7, 0xb3, 0x7b, 0xf6, 0xf1, 0xff, 0xe3,
    0xdb, 0xab, 0x4b, 0x96, 0x31, 0x62, 0xc4, 0x95, 0x37, 0x6e, 0xdc, 0xa5, 0x57, 0xae, 0x41, 0x82,
    0x19, 0x32, 0x64, 0xc8, 0x8d, 0x07, 0x0e, 0x1c, 0x38, 0x70, 0xe0, 0xdd, 0xa7, 0x53, 0xa6, 0x51,
    0xa2, 0x59, 0xb2, 0x79, 0xf2, 0xf9, 0xef, 0xc3, 0x9b, 0x2b, 0x56, 0xac, 0x45, 0x8a, 0x09, 0x12,
    0x24, 0x48, 0x90, 0x3d, 0x7a, 0xf4, 0xf5, 0xf7, 0xf3, 0xfb, 0xeb, 0xcb, 0x8b, 0x0b, 0x16, 0x2c,
    0x58, 0xb0, 0x7d, 0xfa, 0xe9, 0xcf, 0x83, 0x1b, 0x36, 0x6c, 0xd8, 0xad, 0x47, 0x8e, 0x01, 0x02,
};

static const uint8_t gf_log[256] = {
    0x00, 0x00, 0x01, 0x19, 0x02, 0x32, 0x1a, 0xc6, 0x03, 0xdf, 0x33, 0xee, 0x1b, 0x68, 0xc7, 0x4b,
    0x04, 0x64, 0xe0, 0x0e, 0x34, 0x8d, 0xef, 0x81, 0x1c, 0xc1, 0x69, 0xf8, 0xc8, 0x08, 0x4c, 0x71,
    0x05, 0x8a, 0x65, 0x2f, 0xe1, 0x24, 0x0f, 0x21, 0x35, 0x93, 0x8e, 0xda, 0xf0, 0x12, 0x82, 0x45,
    0x1d, 0xb5, 0xc2, 0x7d, 0x6a, 0x27, 0xf9, 0xb9, 0xc9, 0x9a, 0x09, 0x78, 0x4d, 0xe4, 0x72, 0xa6,
    0x06, 0xbf, 0x8b, 0x62, 0x66, 0xdd, 0x30, 0xfd, 0xe2, 0x98, 0x25, 0xb3, 0x10, 0x91, 0x22, 0x88,
    0x36, 0xd0, 0x94, 0xce, 0x8f, 0x96, 0xdb, 0xbd, 0xf1, 0xd2, 0x13, 0x5c, 0x83, 0x38, 0x46, 0x40,
    0x1e, 0x42, 0xb6, 0xa3, 0xc3, 0x48, 0x7e, 0x6e, 0x6b, 0x3a, 0x28, 0x54, 0xfa, 0x85, 0xba, 0x3d,
    0xca, 0x5e, 0x9b, 0x9f, 0x0a, 0x15, 0x79, 0x2b, 0x4e, 0xd4, 0xe5, 0xac, 0x73, 0xf3, 0xa7, 0x57,
    0x07, 0x70, 0xc0, 0xf7, 0x8c, 0x80, 0x63, 0x0d, 0x67, 0x4a, 0xde, 0xed, 0x31, 0xc5, 0xfe, 0x18,
    0xe3, 0xa5, 0x99, 0x77, 0x26, 0xb8, 0xb4, 0x7c, 0x11, 0x44, 0x92, 0xd9, 0x23, 0x20, 0x89, 0x2e,
    0x37, 0x3f, 0xd1, 0x5b, 0x95, 0xbc, 0xcf, 0xcd, 0x90, 0x87, 0x97, 0xb2, 0xdc, 0xfc, 0xbe, 0x61,
    0xf2, 0x56, 0xd3, 0xab, 0x14, 0x2a, 0x5d, 0x9e, 0x84, 0x3c, 0x39, 0x53, 0x47, 0x6d, 0x41, 0xa2,
    0x1f, 0x2d, 0x43, 0xd8, 0xb7, 0x7b, 0xa4, 0x76, 0xc4, 0x17, 0x49, 0xec, 0x7f, 0x0c, 0x6f, 0xf6,
    0x6c, 0xa1, 0x3b, 0x52, 0x29, 0x9d, 0x55, 0xaa, 0xfb, 0x60, 0x86, 0xb1, 0xbb, 0xcc, 0x3e, 0x5a,
    0xcb, 0x59, 0x5f, 0xb0, 0x9c, 0xa9, 0xa0, 0x51, 0x0b, 0xf5, 0x16, 0xeb, 0x7a, 0x75, 0x2c, 0xd7,
    0x4f, 0xae, 0xd5, 0xe9, 0xe6, 0xe7, 0xad, 0xe8, 0x74, 0xd6, 0xf4, 0xea, 0xa8, 0x50, 0x58, 0xaf,
};

static inline __attribute__((always_inline))
uint8_t gf_mul(uint8_t a, uint8_t b){
    return (a && b) ? gf_exp[(uint16_t)gf_log[a] + gf_log[b]] : 0;
}
static inline __attribute__((always_inline))
uint8_t gf_inv(uint8_t a){ return gf_exp[255u - gf_log[a]]; }

/* ---- Reed-Solomon, first root zero, systematic (data then parity) ---- */
static void rs_gen(uint8_t *g, uint8_t nsym){
    g[0] = 1;
    for(uint8_t i = 0; i < nsym; i++){
        uint8_t root = gf_exp[i];
        g[i + 1u] = 0;
        for(int j = i + 1; j > 0; j--)
            g[j] = (uint8_t)(g[j] ^ gf_mul(g[j - 1], root));
    }
}

static void rs_encode(const uint8_t *data, uint16_t len, uint8_t nsym, uint8_t *par){
    uint8_t g[17];
    uint8_t rem[16];
    rs_gen(g, nsym);
    memset(rem, 0, nsym);
    for(uint16_t i = 0; i < len; i++){
        uint8_t f = (uint8_t)(data[i] ^ rem[0]);
        for(uint8_t j = 0; j + 1u < nsym; j++) rem[j] = rem[j + 1u];
        rem[nsym - 1u] = 0;
        for(uint8_t j = 0; j < nsym; j++) rem[j] ^= gf_mul(f, g[j + 1u]);
    }
    memcpy(par, rem, nsym);
}

/* Corrects up to nsym/2 symbol errors in block[0..dlen+nsym).  Returns the
 * number of corrected symbols, or -1 when it cannot decode. */
static int rs_decode(uint8_t *blk, uint16_t dlen, uint8_t nsym){
    uint16_t n = (uint16_t)(dlen + nsym);
    uint8_t S[16], C[18], B[18], T[18], om[16];
    int L = 0, m = 1, k;
    uint8_t b = 1, d;
    bool clean = true;

    memset(C, 0, sizeof C); memset(B, 0, sizeof B);
    for(k = 0; k < nsym; k++){
        uint8_t x = gf_exp[k], s = 0;
        for(uint16_t i = 0; i < n; i++) s = (uint8_t)(gf_mul(s, x) ^ blk[i]);
        S[k] = s;
        if(s) clean = false;
    }
    if(clean) return 0;

    C[0] = B[0] = 1;
    for(k = 0; k < nsym; k++){
        d = S[k];
        for(int i = 1; i <= L; i++) d ^= gf_mul(C[i], S[k - i]);
        if(!d){ m++; continue; }
        memcpy(T, C, sizeof C);
        uint8_t coef = gf_mul(d, gf_inv(b));
        for(int i = 0; i <= nsym && i + m <= nsym; i++)
            if(B[i]) C[i + m] ^= gf_mul(coef, B[i]);
        if(2 * L <= k){
            L = k + 1 - L;
            memcpy(B, T, sizeof B);
            b = d;
            m = 1;
        } else m++;
    }
    if(!L || 2 * L > nsym) return -1;

    memset(om, 0, sizeof om);
    for(int i = 0; i < nsym; i++)
        for(int j = 0; j <= L && i + j < nsym; j++)
            om[i + j] ^= gf_mul(S[i], C[j]);

    int errs = 0;
    for(uint16_t p = 0; p < n; p++){
        int e = (255 - (int)((n - 1u - p) % 255u)) % 255;
        uint8_t xinv = gf_exp[e];
        uint8_t v = 0;
        for(int i = L; i >= 0; i--) v = (uint8_t)(gf_mul(v, xinv) ^ C[i]);
        if(v) continue;
        uint8_t o = 0;
        for(int i = (int)nsym - 1; i >= 0; i--) o = (uint8_t)(gf_mul(o, xinv) ^ om[i]);
        uint8_t dv = 0;
        for(int i = 1; i <= L; i += 2)
            dv ^= gf_mul(C[i], gf_exp[((i - 1) * e) % 255]);
        if(!dv) return -1;
        uint8_t x = gf_exp[(int)((n - 1u - p) % 255u)];
        blk[p] ^= gf_mul(x, gf_mul(o, gf_inv(dv)));
        errs++;
    }
    if(errs != L) return -1;

    for(k = 0; k < nsym; k++){
        uint8_t x = gf_exp[k], s = 0;
        for(uint16_t i = 0; i < n; i++) s = (uint8_t)(gf_mul(s, x) ^ blk[i]);
        if(s) return -1;
    }
    return errs;
}

/* ---- bit scrambling, x^9 + x^4 + 1, reset per unit ---- */
static void scramble(const uint8_t *in, uint8_t *out, uint16_t len){
    uint16_t st = 0x00Fu;
    uint16_t ob = 0;
    uint8_t om = 0x80;
    bool skipping = true;
    memset(out, 0, len);
    for(uint16_t i = 0; i < len; i++){
        for(uint8_t m = 0x80; m; m >>= 1){
            unsigned b = (in[i] & m) != 0;
            unsigned s = ((st >> 4) ^ st) & 1u;
            st = (uint16_t)(((((b ^ st) & 1u) << 9) | (st ^ ((st & 1u) << 4))) >> 1);
            if(i == 0 && m == 0x04) skipping = false;
            if(!skipping){
                if(s) out[ob] |= om;
                om >>= 1;
                if(!om){ om = 0x80; ob++; }
            }
        }
    }
    for(uint8_t i = 0; i < 5u; i++){
        unsigned s = ((st >> 4) ^ st) & 1u;
        st = (uint16_t)((((st & 1u) << 9) | (st ^ ((st & 1u) << 4))) >> 1);
        if(s) out[ob] |= om;
        om >>= 1;
        if(!om){ om = 0x80; ob++; }
    }
}

static void descramble(uint8_t *buf, uint16_t len){
    uint16_t st = 0x1F0u;
    for(uint16_t i = 0; i < len; i++){
        uint8_t v = 0;
        for(uint8_t m = 0x80; m; m >>= 1){
            unsigned b = (buf[i] & m) != 0;
            unsigned o = (b ^ st) & 1u;
            st = (uint16_t)(((st >> 1) | (b << 8)) ^ (b << 3));
            if(o) v |= m;
        }
        buf[i] = v;
    }
}

/* ---- header fields (MSB first across descending bytes) ---- */
static void hset(uint8_t *h, uint8_t bit, int idx, uint8_t w, unsigned v){
    while(w--){ if(v & 1u) h[idx] |= (uint8_t)(1u << bit); v >>= 1; idx--; }
}
static unsigned hget(const uint8_t *h, uint8_t bit, int idx, uint8_t w){
    unsigned v = 0;
    idx -= w - 1;
    while(w--){ v = (v << 1) | ((h[idx] >> bit) & 1u); idx++; }
    return v;
}

/* ---- AX.25 PID <-> IL2P 4-bit code ---- */
static const uint8_t pid_tab[16] = {
    0xF0, 0xF0, 0x20, 0x01, 0x06, 0x07, 0x08, 0xF0,
    0xF0, 0xF0, 0xF0, 0xCC, 0xCD, 0xCE, 0xCF, 0xF0
};
static int pid_code(uint8_t p){
    if((p & 0x30u) == 0x20u || (p & 0x30u) == 0x10u) return 2;
    switch(p){
        case 0x01: return 3;
        case 0x06: return 4;
        case 0x07: return 5;
        case 0x08: return 6;
        case 0xCC: return 0xB;
        case 0xCD: return 0xC;
        case 0xCE: return 0xD;
        case 0xCF: return 0xE;
        case 0xF0: return 0xF;
        default: return -1;
    }
}

/* AX.25 U-frame opcode <-> IL2P 3-bit code (P/F cleared). */
static const uint8_t u_ctl[8] = { 0x2F, 0x43, 0x0F, 0x63, 0x87, 0x03, 0xAF, 0xE3 };

static int six(const uint8_t *a, uint8_t *o){
    for(uint8_t i = 0; i < 6u; i++){
        uint8_t c = (uint8_t)(a[i] >> 1);
        if(c == ' ') c = 0;
        else if((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) c = (uint8_t)(c - 0x20);
        else return 0;
        o[i] = c;
    }
    return 1;
}

typedef struct {
    uint8_t nblocks, bsmall, blarge, nlarge, nsmall, npar;
} plan_t;

static void plan_blocks(uint16_t payload, uint8_t max_fec, plan_t *p){
    memset(p, 0, sizeof *p);
    if(!payload) return;
    uint16_t div = max_fec ? 239u : 247u;
    p->nblocks = (uint8_t)((payload + div - 1u) / div);
    p->bsmall = (uint8_t)(payload / p->nblocks);
    p->blarge = (uint8_t)(p->bsmall + 1u);
    p->nlarge = (uint8_t)(payload - p->nblocks * p->bsmall);
    p->nsmall = (uint8_t)(p->nblocks - p->nlarge);
    if(max_fec) p->npar = 16;
    else p->npar = p->bsmall <= 61u ? 2u : p->bsmall <= 123u ? 4u :
                   p->bsmall <= 185u ? 6u : 8u;
}

uint16_t il2p_encode(const uint8_t *f, uint16_t n, uint8_t max_fec,
                     uint8_t *out, uint16_t cap){
    uint8_t hdr[IL2P_HDR_LEN];
    const uint8_t *payload;
    uint16_t plen, info_off = 0;
    uint8_t type = 0, ui = 0, pcode = 0, ctl = 0;
    bool type1 = false;

    /* Type 1 carries the 15/16-byte AX.25 header in the IL2P header, so its
     * input can be up to IL2P_MAX_PAYLOAD + 16 bytes. Anything not
     * representable as type 1 (including SABME, unknown PIDs, and short
     * type-0 payloads such as Winlink's B2 terminator) falls back to type 0.
     * Only a type-0 frame itself over IL2P_MAX_PAYLOAD is rejected. */
    if(n > IL2P_MAX_PAYLOAD + 16u) return 0;
    memset(hdr, 0, sizeof hdr);

    /* Type 1: two addresses, modulo 8, a translatable control and PID. */
    if(n >= 15u && !(f[6] & 1u) && (f[13] & 1u) &&
       six(f, hdr) && six(f + 7, hdr + 6)){
        uint8_t c = f[14];
        uint8_t dc = (uint8_t)((f[6] >> 7) & 1u);
        hdr[12] = (uint8_t)((((f[6] >> 1) & 0x0Fu) << 4) | ((f[13] >> 1) & 0x0Fu));
        if((c & 1u) == 0){                      /* I frame */
            int pc = (n >= 16u) ? pid_code(f[15]) : -1;
            if(pc >= 0){
                pcode = (uint8_t)pc;
                ctl = (uint8_t)((((c >> 4) & 1u) << 6) | (((c >> 5) & 7u) << 3) | ((c >> 1) & 7u));
                info_off = 16;
                type1 = true;
            }
        } else if((c & 3u) == 1u){              /* S frame */
            pcode = 0;
            ctl = (uint8_t)((((c >> 4) & 1u) << 6) | (((c >> 5) & 7u) << 3) |
                            (dc << 2) | ((c >> 2) & 3u));
            info_off = 15;
            type1 = true;
        } else {                                /* U frame */
            uint8_t m = (uint8_t)(c & 0xEFu), op = 0xFFu;
            for(uint8_t i = 0; i < 8u; i++) if(u_ctl[i] == m){ op = i; break; }
            if(op != 0xFFu){
                ui = (uint8_t)(m == 0x03u);
                if(ui){
                    int pc = (n >= 16u) ? pid_code(f[15]) : -1;
                    if(pc >= 0){
                        pcode = (uint8_t)pc;
                        info_off = 16;
                        type1 = true;
                    }
                } else {
                    pcode = 1;
                    info_off = 15;
                    type1 = true;
                }
                if(type1)
                    ctl = (uint8_t)((((c >> 4) & 1u) << 6) | (op << 3) | (dc << 2));
            }
        }
        if(type1 && n - info_off > IL2P_MAX_PAYLOAD)
            type1 = false;
    }

    if(type1){
        type = 1;
        payload = f + info_off;
        plen = (uint16_t)(n - info_off);
        hset(hdr, 6, 0, 1, ui);
        hset(hdr, 6, 4, 4, pcode);
        hset(hdr, 6, 11, 7, ctl);
    } else {
        if(n > IL2P_MAX_PAYLOAD) return 0;
        memset(hdr, 0, sizeof hdr);
        payload = f;
        plen = n;
    }

    hset(hdr, 7, 0, 1, max_fec);
    hset(hdr, 7, 1, 1, type);
    hset(hdr, 7, 11, 10, plen);

    uint16_t o = 0;
    if(cap < IL2P_SYNC_LEN + IL2P_HDR_CODE) return 0;
    out[o++] = 0xF1; out[o++] = 0x5E; out[o++] = 0x48;
    scramble(hdr, out + o, IL2P_HDR_LEN);
    rs_encode(out + o, IL2P_HDR_LEN, IL2P_HDR_PARITY, out + o + IL2P_HDR_LEN);
    o += IL2P_HDR_CODE;

    plan_t p; plan_blocks(plen, max_fec, &p);
    uint16_t off = 0;
    for(int large = 1; large >= 0; large--){
        uint8_t cnt = large ? p.nlarge : p.nsmall;
        uint8_t size = large ? p.blarge : p.bsmall;
        for(uint8_t i = 0; i < cnt; i++){
            if((uint32_t)o + size + p.npar > cap) return 0;
            scramble(payload + off, out + o, size);
            rs_encode(out + o, size, p.npar, out + o + size);
            o = (uint16_t)(o + size + p.npar);
            off = (uint16_t)(off + size);
        }
    }
    return o;
}

void il2p_rx_reset(il2p_rx_t *r){
    memset(r, 0, sizeof *r);
}

/* Parse the RS-decoded, unscrambled header.  Returns 0, or -1 to drop. */
static int hdr_prepare(il2p_rx_t *r, uint16_t cap, uint16_t outcap){
    uint8_t type = (uint8_t)hget(r->hdr, 7, 1, 1);
    r->max_fec = (uint8_t)hget(r->hdr, 7, 0, 1);
    r->payload_len = (uint16_t)hget(r->hdr, 7, 11, 10);

    if(type == 0){
        r->hdr_out = 0;
    } else {
        uint8_t pc = (uint8_t)hget(r->hdr, 6, 4, 4);
        r->hdr_out = (uint8_t)(15u + (pc >= 2 ? 1u : 0u));
    }

    plan_t p;
    plan_blocks(r->payload_len, r->max_fec, &p);
    r->nblocks = p.nblocks; r->bsmall = p.bsmall; r->blarge = p.blarge;
    r->nlarge = p.nlarge; r->nsmall = p.nsmall; r->npar = p.npar;

    uint32_t total = IL2P_HDR_CODE;
    total += (uint32_t)r->nsmall * (r->bsmall + r->npar);
    total += (uint32_t)r->nlarge * (r->blarge + r->npar);
    if(total > cap) return -1;
    if((uint32_t)r->hdr_out + r->payload_len > outcap) return -1;
    r->need = (uint16_t)total;
    return 0;
}

/* Write the AX.25 header in front of the payload; returns its length. */
static uint16_t build_header(const il2p_rx_t *r, uint8_t *out){
    const uint8_t *h = r->hdr;
    uint8_t type = (uint8_t)hget(h, 7, 1, 1);
    if(type == 0) return 0;

    uint8_t ui = (uint8_t)hget(h, 6, 0, 1);
    uint8_t pc = (uint8_t)hget(h, 6, 4, 4);
    uint8_t ctl = (uint8_t)hget(h, 6, 11, 7);
    uint8_t s = (uint8_t)((ctl >> 6) & 1u);
    uint8_t cr = (uint8_t)((ctl >> 2) & 1u);
    uint8_t c, pid = 0, has = 0, dc;

    if(pc == 0){                                /* S frame */
        c = (uint8_t)(0x01u | ((ctl & 3u) << 2) | (s << 4) | (((ctl >> 3) & 7u) << 5));
        dc = cr;
    } else if(pc == 1){                         /* U frame, not UI */
        c = (uint8_t)(u_ctl[(ctl >> 3) & 7u] | (s << 4));
        dc = cr;
    } else if(ui){                              /* UI */
        c = (uint8_t)(u_ctl[5] | (s << 4));
        pid = pid_tab[pc]; has = 1; dc = cr;
    } else {                                    /* I frame (always a command) */
        c = (uint8_t)(((ctl & 7u) << 1) | (s << 4) | (((ctl >> 3) & 7u) << 5));
        pid = pid_tab[pc]; has = 1; dc = 1;
    }

    for(uint8_t i = 0; i < 6u; i++){
        out[i] = (uint8_t)((((h[i] & 0x3Fu) + 0x20u) << 1));
        out[7 + i] = (uint8_t)((((h[6 + i] & 0x3Fu) + 0x20u) << 1));
    }
    out[6] = (uint8_t)(0x60u | (((h[12] >> 4) & 0x0Fu) << 1) | (dc ? 0x80u : 0u));
    out[13] = (uint8_t)(0x60u | ((h[12] & 0x0Fu) << 1) | (dc ? 0u : 0x80u) | 1u);
    out[14] = c;
    if(has) out[15] = pid;
    return (uint16_t)(15u + (has ? 1u : 0u));
}

int il2p_rx_bit(il2p_rx_t *r, uint8_t bit, uint8_t *buf, uint16_t cap,
                uint8_t *out, uint16_t outcap, uint16_t *outlen){
    if(r->state == 0){
        /* Hunt in both polarities: some radios invert the audio, and unlike
         * NRZI, IL2P cannot absorb that. */
        r->sync = (r->sync << 1) | (bit & 1u);
        r->sync_inv = (r->sync_inv << 1) | ((bit & 1u) ^ 1u);
        uint8_t hit = 0;
        uint32_t x = r->sync ^ 0x00F15E48u;
        uint8_t bad = 0;
        for(uint8_t i = 0; i < 24u && bad < 2u; i++) bad = (uint8_t)(bad + ((x >> i) & 1u));
        if(bad <= 1u) hit = 1;
        else {
            x = r->sync_inv ^ 0x00F15E48u;
            bad = 0;
            for(uint8_t i = 0; i < 24u && bad < 2u; i++) bad = (uint8_t)(bad + ((x >> i) & 1u));
            if(bad <= 1u){ hit = 2; r->inv = 1; }
        }
        if(hit){
            if(hit == 1) r->inv = 0;
#ifdef IL2P_DEBUG
            printf("sync at n=%u inv=%u\n", r->n, r->inv);
#endif
            r->state = 1; r->n = 0; r->nbits = 0; r->byte = 0;
        }
        return 0;
    }

    bit ^= r->inv;
    r->byte = (uint8_t)((r->byte << 1) | (bit & 1u));
    if(++r->nbits < 8u) return 0;
    r->nbits = 0;
    if(r->n >= cap){ il2p_rx_reset(r); return 0; }
    buf[r->n++] = r->byte;
    r->byte = 0;

    if(r->state == 1){
        if(r->n < IL2P_HDR_CODE) return 0;
        if(rs_decode(buf, IL2P_HDR_LEN, IL2P_HDR_PARITY) < 0){
#ifdef IL2P_DEBUG
            printf("hdr rs fail\n");
#endif
            il2p_rx_reset(r); return 0; }
        descramble(buf, IL2P_HDR_LEN);
        memcpy(r->hdr, buf, IL2P_HDR_LEN);
        if(hdr_prepare(r, cap, outcap) < 0){
#ifdef IL2P_DEBUG
            printf("hdr prepare fail\n");
#endif
            il2p_rx_reset(r); return 0; }
        r->state = 2;
    }

    if(r->state != 2 || r->n < r->need) return 0;

    uint16_t hlen = build_header(r, out);
    if(hlen != r->hdr_out){ il2p_rx_reset(r); return 0; }

    uint16_t plen = 0, off = IL2P_HDR_CODE;
    for(int large = 1; large >= 0; large--){
        uint8_t cnt = large ? r->nlarge : r->nsmall;
        uint8_t size = large ? r->blarge : r->bsmall;
        for(uint8_t i = 0; i < cnt; i++){
            if(rs_decode(buf + off, size, r->npar) < 0){
#ifdef IL2P_DEBUG
                printf("payload rs fail block off=%u size=%u npar=%u\n", off, size, r->npar);
#endif
                il2p_rx_reset(r); return 0; }
            descramble(buf + off, size);
            memcpy(out + hlen + plen, buf + off, size);
            plen = (uint16_t)(plen + size);
            off = (uint16_t)(off + size + r->npar);
        }
    }
    if(plen != r->payload_len){
#ifdef IL2P_DEBUG
        printf("plen %u != %u\n", plen, r->payload_len);
#endif
        il2p_rx_reset(r); return 0; }

    il2p_rx_reset(r);
    *outlen = (uint16_t)(hlen + plen);
    return 1;
}

#ifdef IL2P_TEST
/* Host-test hooks (compiled only for test/il2p_test.c). */
void il2p_test_scramble(const uint8_t *in, uint8_t *out, uint16_t len){ scramble(in, out, len); }
void il2p_test_descramble(uint8_t *b, uint16_t len){ descramble(b, len); }
void il2p_test_rs_encode(const uint8_t *d, uint16_t n, uint8_t ns, uint8_t *p){ rs_encode(d, n, ns, p); }
int  il2p_test_rs_decode(uint8_t *b, uint16_t n, uint8_t ns){ return rs_decode(b, n, ns); }
#endif
