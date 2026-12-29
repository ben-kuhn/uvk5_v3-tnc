/* FX.25 framing for the KISS TNC: standard correlation tags, shortened
 * Reed-Solomon blocks, incremental receiver jobs and encoder.
 * Licensed under the Apache License, Version 2.0. */
#include <string.h>
#include "fx25.h"

#define FX25_GOOD_FCS 0xF0B8u

typedef struct {
    uint64_t value;
    uint8_t kdata;
    uint8_t nroots;
} fx25_tag_t;

static const fx25_tag_t fx_tags[11] = {
    { 0xB74DB7DF8A532F3EULL, 239, 16 },
    { 0x26FF60A600CC8FDEULL, 128, 16 },
    { 0xC7DC0508F3D9B09EULL,  64, 16 },
    { 0x8F056EB4369660EEULL,  32, 16 },
    { 0x6E260B1AC5835FAEULL, 223, 32 },
    { 0xFF94DC634F1CFF4EULL, 128, 32 },
    { 0x1EB7B9CDBC09C00EULL,  64, 32 },
    { 0xDBF869BD2DBB1776ULL,  32, 32 },
    { 0x3ADB0C13DEAE2836ULL, 191, 64 },
    { 0xAB69DB6A543188D6ULL, 128, 64 },
    { 0x4A4ABEC4A724B796ULL,  64, 64 },
};

static const uint8_t fx_gf_exp[512] = {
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
static const uint8_t fx_gf_log[256] = {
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


static const uint16_t fx_crc_nib[16] = {
    0x0000u, 0x1081u, 0x2102u, 0x3183u, 0x4204u, 0x5285u, 0x6306u, 0x7387u,
    0x8408u, 0x9489u, 0xA50Au, 0xB58Bu, 0xC60Cu, 0xD68Du, 0xE70Eu, 0xF78Fu
};

static inline uint8_t gf_mul(uint8_t a, uint8_t b){
    return (a && b) ? fx_gf_exp[(uint16_t)fx_gf_log[a] + fx_gf_log[b]] : 0;
}
static inline uint8_t gf_inv(uint8_t a){
    return fx_gf_exp[255u - fx_gf_log[a]];
}
static inline uint16_t crc_byte(uint16_t c, uint8_t v){
    c ^= v;
    c = (uint16_t)((c >> 4) ^ fx_crc_nib[c & 0x0Fu]);
    c = (uint16_t)((c >> 4) ^ fx_crc_nib[c & 0x0Fu]);
    return c;
}
static inline uint8_t popc32(uint32_t x){
    x = x - ((x >> 1) & 0x55555555u);
    x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
    x = (x + (x >> 4)) & 0x0F0F0F0Fu;
    x += x >> 8;
    x += x >> 16;
    return (uint8_t)(x & 0x3Fu);
}
static inline uint8_t popc64(uint64_t x){
    return (uint8_t)(popc32((uint32_t)x) + popc32((uint32_t)(x >> 32)));
}

static void rs_generator(uint8_t *g, uint8_t nroots){
    g[0] = 1;
    for(uint8_t i = 0; i < nroots; i++){
        uint8_t root = fx_gf_exp[1u + i];
        g[i + 1u] = 0;
        for(int j = i + 1; j > 0; j--)
            g[j] = (uint8_t)(g[j] ^ gf_mul(g[j - 1u], root));
    }
}

static void rs_encode(const uint8_t *data, uint16_t len, uint8_t nroots,
                      uint8_t *parity){
    uint8_t g[FX25_MAX_CHECK + 1];
    uint8_t rem[FX25_MAX_CHECK];
    rs_generator(g, nroots);
    memset(rem, 0, nroots);
    for(uint16_t i = 0; i < len; i++){
        uint8_t f = (uint8_t)(data[i] ^ rem[0]);
        for(uint8_t j = 0; j + 1u < nroots; j++) rem[j] = rem[j + 1u];
        rem[nroots - 1u] = 0;
        for(uint8_t j = 0; j < nroots; j++)
            rem[j] = (uint8_t)(rem[j] ^ gf_mul(f, g[j + 1u]));
    }
    memcpy(parity, rem, nroots);
}

void fx25_rx_init(fx25_rx_t *r, uint8_t *block, uint8_t *syn){
    memset(r, 0, sizeof *r);
    r->block = block;
    r->syn = syn;
}

bool fx25_syn_clean(const fx25_rx_t *r){
    for(uint8_t k = 0; k < r->nroots; k++)
        if(r->syn[k]) return false;
    return true;
}

static inline void syn_byte(fx25_rx_t *r, uint8_t b){
    for(uint8_t k = 0; k < r->nroots; k++)
        r->syn[k] = (uint8_t)(gf_mul(r->syn[k], fx_gf_exp[1u + k]) ^ b);
}

static inline void hash_byte(fx25_rx_t *r, uint8_t b){
    r->hash = (r->hash << 5) | (r->hash >> 27);
    r->hash ^= b;
}

int fx25_rx_bit(fx25_rx_t *r, uint8_t bit){
    if(r->hold) r->hold--;
    if(r->state == 0){
        r->accum >>= 1;
        if(bit) r->accum |= 1ULL << 63;
        uint32_t pfx = (uint32_t)(r->accum >> 40);
        for(uint8_t c = 0; c < 11u; c++){
            if(popc32(pfx ^ (uint32_t)(fx_tags[c].value & 0x00FFFFFFu)) <= 1u){
                r->hold = 64u;
                break;
            }
        }
        for(uint8_t c = 0; c < 11u; c++){
            if(popc64(r->accum ^ fx_tags[c].value) <= 8u){
                if(r->job){ r->accum = 0; return 0; }
                r->ctag = c;
                r->kdata = fx_tags[c].kdata;
                r->nroots = fx_tags[c].nroots;
                r->coffs = (uint8_t)(FX25_BLOCK - r->nroots);
                memset(r->block, 0, FX25_BLOCK);
                memset(r->syn, 0, FX25_MAX_CHECK);
                r->dlen = 0; r->clen = 0; r->imask = 1u;
                r->hash = 0x811C9DC5u ^ (uint32_t)c ^ ((uint32_t)r->kdata << 8);
                r->hold = 64u;
                r->state = 1;
                return FX25_EV_TAG;
            }
        }
        return 0;
    }
    uint8_t b;
    if(r->state == 1){
        uint8_t *p = &r->block[r->dlen];
        if(bit) *p |= r->imask;
        r->imask = (uint8_t)(r->imask << 1);
        if(!r->imask){
            r->imask = 1u;
            b = *p;
            syn_byte(r, b);
            hash_byte(r, b);
            r->dlen++;
            if(r->dlen >= r->kdata){
                uint8_t pad = (uint8_t)(r->coffs - r->kdata);
                if(pad){
                    for(uint8_t k = 0; k < r->nroots; k++){
                        uint16_t e = (uint16_t)((uint32_t)(1u + k) * pad) % 255u;
                        r->syn[k] = gf_mul(r->syn[k], fx_gf_exp[e]);
                    }
                }
                r->state = 2;
                r->clen = 0;
                r->imask = 1u;
            }
        }
        return 0;
    }
    if(r->state == 2){
        uint8_t *p = &r->block[r->coffs + r->clen];
        if(bit) *p |= r->imask;
        r->imask = (uint8_t)(r->imask << 1);
        if(!r->imask){
            r->imask = 1u;
            b = *p;
            syn_byte(r, b);
            hash_byte(r, b);
            r->clen++;
            if(r->clen >= r->nroots){
                r->state = 0;
                r->accum = 0;
                r->hold = 0;
                r->job = 1u;
                r->frame_len = 0;
                r->frame_key = 0;
                return FX25_EV_BLOCK;
            }
        }
    }
    return 0;
}

static void unstuff_init(fx25_work_t *w){
    w->phase = 1;
    w->bitpos = 0;
    w->started = 0;
    w->sr = 0; w->ones = 0; w->obyte = 0; w->nb = 0;
    w->outlen = 0;
    w->crc = 0xFFFFu;
}

void fx25_job_start(fx25_rx_t *r, fx25_work_t *w){
    memset(w, 0, sizeof *w);
    w->r = r;
    memcpy(w->S, r->syn, r->nroots);
    bool clean = true;
    for(uint8_t k = 0; k < r->nroots; k++)
        if(w->S[k]) clean = false;
    if(clean){
        unstuff_init(w);
    } else {
        w->phase = 2;
        w->C[0] = 1; w->B[0] = 1;
        w->L = 0; w->m = 1; w->b = 1; w->k = 0;
    }
}

static int fail_job(fx25_work_t *w){
    w->phase = 0xFF;
    return -1;
}

int fx25_job_step(fx25_work_t *w){
    fx25_rx_t *r = w->r;
    if(w->phase == 1){
        if(!w->started){
            uint16_t limit = (uint16_t)r->kdata * 8u;
            while(w->bitpos + 8u <= limit &&
                  r->block[w->bitpos >> 3] == 0x7Eu) w->bitpos += 8u;
            if(w->bitpos + 8u > limit) return fail_job(w);
            w->started = 1;
        }
        for(uint8_t n = 0; n < 64u; n++){
            if(w->bitpos >= (uint16_t)r->kdata * 8u) return fail_job(w);
            uint8_t bit = (uint8_t)((r->block[w->bitpos >> 3] >> (w->bitpos & 7u)) & 1u);
            w->bitpos++;
            w->sr = (uint8_t)((w->sr >> 1) | (bit << 7));
            if(w->sr == 0x7Eu){
                if(w->nb != 7u) return fail_job(w);
                if(w->outlen < 17u) return fail_job(w);
                if(w->crc != FX25_GOOD_FCS) return fail_job(w);
                r->frame_len = (uint16_t)(w->outlen - 2u);
                r->frame_key = (uint16_t)(r->block[r->frame_len] |
                                          ((uint16_t)r->block[r->frame_len + 1u] << 8));
                w->phase = 0;
                return 1;
            }
            if(bit){
                if(++w->ones > 6u) return fail_job(w);
            } else {
                if(w->ones == 5u){ w->ones = 0; continue; }
                w->ones = 0;
            }
            if(bit) w->obyte |= (uint8_t)(1u << w->nb);
            if(++w->nb == 8u){
                if(w->outlen >= r->kdata) return fail_job(w);
                w->crc = crc_byte(w->crc, w->obyte);
                r->block[w->outlen++] = w->obyte;
                w->obyte = 0; w->nb = 0;
            }
        }
        return 0;
    }
    if(w->phase == 2){
        uint8_t k = w->k;
        uint8_t d = w->S[k];
        for(int i = 1; i <= w->L; i++)
            d = (uint8_t)(d ^ gf_mul(w->C[i], w->S[k - (uint8_t)i]));
        if(!d){
            w->m++;
        } else {
            memcpy(w->T, w->C, sizeof w->C);
            uint8_t coef = gf_mul(d, gf_inv(w->b));
            for(int i = 0; i <= r->nroots && i + w->m <= r->nroots; i++)
                if(w->B[i]) w->C[i + w->m] = (uint8_t)(w->C[i + w->m] ^ gf_mul(coef, w->B[i]));
            if((uint16_t)2u * w->L <= k){
                w->L = (uint8_t)(k + 1u - w->L);
                memcpy(w->B, w->T, sizeof w->B);
                w->b = d;
                w->m = 1;
            } else {
                w->m++;
            }
        }
        w->k++;
        if(w->k >= r->nroots){
            if(!w->L || (uint16_t)2u * w->L > r->nroots) return fail_job(w);
            memset(w->om, 0, sizeof w->om);
            w->om_i = 0;
            w->phase = 3;
        }
        return 0;
    }
    if(w->phase == 3){
        uint8_t i = w->om_i;
        for(uint8_t j = 0; j <= w->L && i + j < r->nroots; j++)
            w->om[i + j] = (uint8_t)(w->om[i + j] ^ gf_mul(w->S[i], w->C[j]));
        w->om_i++;
        if(w->om_i >= r->nroots){
            w->p = 0;
            w->errs = 0;
            w->phase = 4;
        }
        return 0;
    }
    if(w->phase == 4){
        uint16_t p = w->p;
        uint8_t e = (p == 254u) ? 0u : (uint8_t)(p + 1u);
        uint8_t xinv = fx_gf_exp[e];
        uint8_t v = 0;
        for(int i = w->L; i >= 0; i--) v = (uint8_t)(gf_mul(v, xinv) ^ w->C[i]);
        if(!v){
            uint8_t o = 0;
            for(int i = (int)r->nroots - 1; i >= 0; i--)
                o = (uint8_t)(gf_mul(o, xinv) ^ w->om[i]);
            uint8_t dv = 0;
            for(int i = 1; i <= w->L; i += 2)
                dv ^= gf_mul(w->C[i], fx_gf_exp[((i - 1) * e) % 255]);
            if(!dv) return fail_job(w);
            r->block[p] ^= gf_mul(o, gf_inv(dv));
            w->errs++;
            if(w->errs > w->L) return fail_job(w);
        }
        w->p++;
        if(w->p >= FX25_BLOCK){
            if(w->errs != w->L) return fail_job(w);
            unstuff_init(w);
        }
        return 0;
    }
    return fail_job(w);
}

static int put_bit(uint8_t *buf, uint16_t *pos, uint8_t bit){
    if(*pos >= FX25_MAX_DATA * 8u) return -1;
    if(bit) buf[*pos >> 3] |= (uint8_t)(1u << (*pos & 7u));
    (*pos)++;
    return 0;
}

int fx25_encode(const uint8_t *frame_fcs, uint16_t len,
                uint8_t *out, uint16_t cap){
    if(cap < 8u + FX25_MAX_DATA + FX25_MAX_CHECK) return 0;
    uint8_t *data = out + 8u;
    memset(data, 0, FX25_MAX_DATA);
    uint16_t pos = 0;
    /* leading HDLC flag, LSB first */
    for(uint8_t i = 0; i < 8u; i++)
        if(put_bit(data, &pos, (uint8_t)((0x7Eu >> i) & 1u))) return 0;
    uint8_t ones = 0;
    for(uint16_t i = 0; i < len; i++){
        uint8_t v = frame_fcs[i];
        for(uint8_t j = 0; j < 8u; j++){
            uint8_t b = (uint8_t)((v >> j) & 1u);
            if(put_bit(data, &pos, b)) return 0;
            if(b){
                if(++ones == 5u){
                    if(put_bit(data, &pos, 0)) return 0;
                    ones = 0;
                }
            } else ones = 0;
        }
    }
    for(uint8_t i = 0; i < 8u; i++)
        if(put_bit(data, &pos, (uint8_t)((0x7Eu >> i) & 1u))) return 0;
    uint16_t dlen = (uint16_t)((pos + 7u) >> 3);
    if(dlen > FX25_MAX_DATA) return 0;
    /* Pad the rest of the RS data area with rotating flag bits, matching
     * standard FX.25 senders; the receiver stops at the closing flag. */
    uint8_t mask = 1u;
    while(pos < FX25_MAX_DATA * 8u){
        if(put_bit(data, &pos, (uint8_t)((0x7Eu & mask) != 0))) return 0;
        mask = (uint8_t)((mask << 1) | (mask >> 7));
    }
    static const uint8_t prefer[6] = { 3, 2, 5, 8, 4, 0 };
    int chosen = -1;
    for(uint8_t i = 0; i < 6u; i++){
        uint8_t c = prefer[i];
        if(dlen <= fx_tags[c].kdata){ chosen = c; break; }
    }
    if(chosen < 0) return 0;
    uint8_t kdata = fx_tags[chosen].kdata;
    uint8_t nroots = fx_tags[chosen].nroots;
    uint8_t krs = (uint8_t)(FX25_BLOCK - nroots);
    memset(data + kdata, 0, (uint16_t)(krs - kdata));
    uint8_t parity[FX25_MAX_CHECK];
    rs_encode(data, krs, nroots, parity);
    uint64_t tag = fx_tags[chosen].value;
    for(uint8_t i = 0; i < 8u; i++)
        out[i] = (uint8_t)(tag >> (8u * i));
    memmove(out + 8u + kdata, parity, nroots);
    return (int)(8u + kdata + nroots);
}
