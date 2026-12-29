/* FX.25 codec tests: encode/decode, all standard tags used by automatic
 * selection, RS error correction, tag bit errors, oversized fallback flag,
 * and back-to-back frames while decode work is spread across tags. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "fx25.h"

static const uint16_t crc_nib[16] = {
    0x0000u, 0x1081u, 0x2102u, 0x3183u, 0x4204u, 0x5285u, 0x6306u, 0x7387u,
    0x8408u, 0x9489u, 0xA50Au, 0xB58Bu, 0xC60Cu, 0xD68Du, 0xE70Eu, 0xF78Fu
};
static uint16_t crc_byte(uint16_t c, uint8_t v){
    c ^= v;
    c = (uint16_t)((c >> 4) ^ crc_nib[c & 0x0F]);
    c = (uint16_t)((c >> 4) ^ crc_nib[c & 0x0F]);
    return c;
}
static uint16_t crc16(const uint8_t *f, uint16_t n){
    uint16_t c = 0xFFFF;
    for(uint16_t i = 0; i < n; i++) c = crc_byte(c, f[i]);
    return (uint16_t)~c;
}
static int make_frame(uint8_t *f, int infolen){
    memset(f, 0, 16);
    const char *d = "Q9RAW", *s = "Q9TNC";
    for(int i = 0; i < 6; i++) f[i] = (uint8_t)(d[i] << 1);
    f[6] = 0x60;
    for(int i = 0; i < 6; i++) f[7 + i] = (uint8_t)(s[i] << 1);
    f[13] = 0x61;
    f[14] = 0x03;
    f[15] = 0x01;
    for(int i = 0; i < infolen; i++)
        f[16 + i] = (uint8_t)(i < 4 ? ('A' + i) : ('a' + (i % 26)));
    return 16 + infolen;
}
/* Test-side FX.25 encoder for all eleven standard tags (including the five
 * that automatic TX selection does not choose). */
static uint8_t tg_exp[512], tg_log[256];
static void tg_init(void){
    uint16_t x = 1;
    for(int i = 0; i < 255; i++){
        tg_exp[i] = (uint8_t)x; tg_log[x] = (uint8_t)i;
        x <<= 1; if(x & 0x100) x ^= 0x11D;
    }
    for(int i = 255; i < 512; i++) tg_exp[i] = tg_exp[i - 255];
}
static uint8_t tg_mul(uint8_t a, uint8_t b){
    return (a && b) ? tg_exp[(uint16_t)tg_log[a] + tg_log[b]] : 0;
}
static void tg_rs(const uint8_t *data, uint16_t len, uint8_t nroots, uint8_t *parity){
    uint8_t g[65], rem[64];
    g[0] = 1;
    for(uint8_t i = 0; i < nroots; i++){
        uint8_t root = tg_exp[1u + i];
        g[i + 1u] = 0;
        for(int j = i + 1; j > 0; j--) g[j] ^= tg_mul(g[j - 1], root);
    }
    memset(rem, 0, nroots);
    for(uint16_t i = 0; i < len; i++){
        uint8_t f = (uint8_t)(data[i] ^ rem[0]);
        for(uint8_t j = 0; j + 1u < nroots; j++) rem[j] = rem[j + 1u];
        rem[nroots - 1u] = 0;
        for(uint8_t j = 0; j < nroots; j++) rem[j] ^= tg_mul(f, g[j + 1u]);
    }
    memcpy(parity, rem, nroots);
}
static const struct { uint64_t tag; uint8_t kdata, nroots; } tg_tags[11] = {
    { 0xB74DB7DF8A532F3EULL, 239, 16 }, { 0x26FF60A600CC8FDEULL, 128, 16 },
    { 0xC7DC0508F3D9B09EULL,  64, 16 }, { 0x8F056EB4369660EEULL,  32, 16 },
    { 0x6E260B1AC5835FAEULL, 223, 32 }, { 0xFF94DC634F1CFF4EULL, 128, 32 },
    { 0x1EB7B9CDBC09C00EULL,  64, 32 }, { 0xDBF869BD2DBB1776ULL,  32, 32 },
    { 0x3ADB0C13DEAE2836ULL, 191, 64 }, { 0xAB69DB6A543188D6ULL, 128, 64 },
    { 0x4A4ABEC4A724B796ULL,  64, 64 },
};
static int tg_encode(const uint8_t *frame_fcs, uint16_t len, int ti, uint8_t *out){
    uint8_t bits[239 * 8], data[239], parity[64];
    uint16_t nbits = 0;
    memset(bits, 0, sizeof bits);
    for(int i = 0; i < 8; i++) bits[nbits++] = (uint8_t)((0x7Eu >> i) & 1u);
    uint8_t ones = 0;
    for(uint16_t i = 0; i < len; i++){
        uint8_t v = frame_fcs[i];
        for(int j = 0; j < 8; j++){
            uint8_t b = (uint8_t)((v >> j) & 1u);
            bits[nbits++] = b;
            if(b){ if(++ones == 5){ bits[nbits++] = 0; ones = 0; } }
            else ones = 0;
        }
    }
    for(int i = 0; i < 8; i++) bits[nbits++] = (uint8_t)((0x7Eu >> i) & 1u);
    uint16_t dlen = (uint16_t)((nbits + 7u) >> 3);
    if(dlen > tg_tags[ti].kdata) return 0;
    uint8_t mask = 1u;
    while(nbits < 239u * 8u){
        bits[nbits++] = (uint8_t)((0x7Eu & mask) != 0);
        mask = (uint8_t)((mask << 1) | (mask >> 7));
    }
    memset(data, 0, sizeof data);
    for(int i = 0; i < 239 * 8; i++) if(bits[i]) data[i >> 3] |= (uint8_t)(1u << (i & 7));
    uint8_t kdata = tg_tags[ti].kdata, nroots = tg_tags[ti].nroots;
    uint8_t krs = (uint8_t)(255u - nroots);
    uint8_t full[255];
    memset(full, 0, sizeof full);
    memcpy(full, data, kdata);
    tg_rs(full, krs, nroots, parity);
    uint64_t tag = tg_tags[ti].tag;
    for(int i = 0; i < 8; i++) out[i] = (uint8_t)(tag >> (8 * i));
    memcpy(out + 8, data, kdata);
    memcpy(out + 8 + kdata, parity, nroots);
    return 8 + kdata + nroots;
}

static int feed_service(const uint8_t *enc, int elen, uint8_t *out,
                        uint16_t *outlen, uint16_t *key, int max_jobs){
    uint8_t block[FX25_BLOCK], syn[FX25_MAX_CHECK];
    fx25_rx_t r;
    fx25_work_t w;
    fx25_rx_init(&r, block, syn);
    int active = 0, got = 0;
    for(int bi = 0; bi < elen; bi++){
        for(int bit = 0; bit < 8; bit++){
            fx25_rx_bit(&r, (uint8_t)((enc[bi] >> bit) & 1u));
            if(r.job && !active){
                fx25_job_start(&r, &w);
                active = 1;
            }
            if(active){
                /* Eight sample steps per 1200-baud bit, as on the radio. */
                for(int s = 0; s < 8; s++){
                    int st = fx25_job_step(&w);
                    if(st == 1){
                        if(got < max_jobs){
                            memcpy(out + got * FX25_MAX_DATA, r.block, r.frame_len);
                            outlen[got] = r.frame_len;
                            key[got] = r.frame_key;
                        }
                        got++;
                        r.job = 0;
                        active = 0;
                        break;
                    }
                    if(st < 0){ r.job = 0; active = 0; break; }
                }
            }
        }
    }
    /* Finish a block whose decode is still in progress after the last bit. */
    while(active){
        int st = fx25_job_step(&w);
        if(st == 1){
            if(got < max_jobs){
                memcpy(out + got * FX25_MAX_DATA, r.block, r.frame_len);
                outlen[got] = r.frame_len;
                key[got] = r.frame_key;
            }
            got++;
            r.job = 0; active = 0;
        } else if(st < 0){ r.job = 0; active = 0; }
    }
    return got;
}
int main(void){
    int fail = 0;
    uint8_t frame[300], frame_fcs[302], enc[400], dec[2][FX25_MAX_DATA];
    uint16_t ol[2], key[2];
    int lens[] = { 4, 20, 40, 60, 100, 140, 180, 0 };
    for(int li = 0; lens[li]; li++){
        int n = make_frame(frame, lens[li]);
        uint16_t fcs = crc16(frame, (uint16_t)n);
        memcpy(frame_fcs, frame, (size_t)n);
        frame_fcs[n] = (uint8_t)fcs;
        frame_fcs[n + 1] = (uint8_t)(fcs >> 8);
        int el = fx25_encode(frame_fcs, (uint16_t)(n + 2), enc, sizeof enc);
        if(el <= 0){
            printf("FAIL encode info=%d\n", lens[li]); fail = 1; continue;
        }
        int got = feed_service(enc, el, dec[0], ol, key, 1);
        if(got != 1 || ol[0] != n || memcmp(dec[0], frame, (size_t)n) != 0 || key[0] != fcs){
            printf("FAIL roundtrip info=%d got=%d len=%u/%d key=%04x/%04x\n",
                   lens[li], got, ol[0], n, key[0], fcs);
            fail = 1;
        } else printf("PASS roundtrip info=%d enc=%d\n", lens[li], el);
    }
    /* RS correction limits for 16 and 64 check bytes. */
    int n = make_frame(frame, 10);
    uint16_t fcs = crc16(frame, (uint16_t)n);
    memcpy(frame_fcs, frame, (size_t)n);
    frame_fcs[n] = (uint8_t)fcs; frame_fcs[n + 1] = (uint8_t)(fcs >> 8);
    int el = fx25_encode(frame_fcs, (uint16_t)(n + 2), enc, sizeof enc);
    uint8_t save[400]; memcpy(save, enc, (size_t)el);
    for(int i = 0; i < 8; i++) enc[8 + (i * 5) % 48] ^= 0xA5;
    int got = feed_service(enc, el, dec[0], ol, key, 1);
    if(got != 1 || ol[0] != n || memcmp(dec[0], frame, (size_t)n) != 0){
        printf("FAIL RS 8 errors got=%d\n", got); fail = 1;
    } else printf("PASS RS 8 errors\n");
    memcpy(enc, save, (size_t)el);
    for(int i = 0; i < 9; i++) enc[8 + (i * 5) % 48] ^= 0xA5;
    got = feed_service(enc, el, dec[0], ol, key, 1);
    if(got != 0){ printf("FAIL RS 9 errors accepted\n"); fail = 1; }
    else printf("PASS RS 9 errors rejected\n");

    n = make_frame(frame, 140);
    fcs = crc16(frame, (uint16_t)n);
    memcpy(frame_fcs, frame, (size_t)n);
    frame_fcs[n] = (uint8_t)fcs; frame_fcs[n + 1] = (uint8_t)(fcs >> 8);
    el = fx25_encode(frame_fcs, (uint16_t)(n + 2), enc, sizeof enc);
    if(el != 8 + 191 + 64){ printf("FAIL max tag expected 263 bytes, got=%d\n", el); fail=1; }
    memcpy(save, enc, (size_t)el);
    for(int i = 0; i < 32; i++) enc[8 + 4 + i * 7] ^= 0x5A;
    got = feed_service(enc, el, dec[0], ol, key, 1);
    if(got != 1 || ol[0] != n || memcmp(dec[0], frame, (size_t)n) != 0){
        printf("FAIL RS 32 errors got=%d\n", got); fail = 1;
    } else printf("PASS RS 32 errors\n");
    memcpy(enc, save, (size_t)el);
    for(int i = 0; i < 33; i++) enc[8 + 4 + i * 7] ^= 0x5A;
    got = feed_service(enc, el, dec[0], ol, key, 1);
    if(got != 0){ printf("FAIL RS 33 errors accepted\n"); fail = 1; }
    else printf("PASS RS 33 errors rejected\n");

    /* Correlation tag with several bit errors. */
    memcpy(enc, save, (size_t)el);
    enc[0] ^= 0x03; enc[1] ^= 0x18; enc[2] ^= 0x81;
    got = feed_service(enc, el, dec[0], ol, key, 1);
    if(got != 1 || ol[0] != n || memcmp(dec[0], frame, (size_t)n) != 0){
        printf("FAIL tag bit errors got=%d\n", got); fail = 1;
    } else printf("PASS tag bit errors\n");

    /* Two back-to-back frames, second has RS errors. */
    uint8_t f2[300], f2_fcs[302], enc2[400];
    int n2 = make_frame(f2, 100);
    uint16_t fcs2 = crc16(f2, (uint16_t)n2);
    memcpy(f2_fcs, f2, (size_t)n2);
    f2_fcs[n2] = (uint8_t)fcs2; f2_fcs[n2 + 1] = (uint8_t)(fcs2 >> 8);
    int el2 = fx25_encode(f2_fcs, (uint16_t)(n2 + 2), enc2, sizeof enc2);
    for(int i = 0; i < 4; i++) enc2[8 + 6 + i * 11] ^= 0x33;
    uint8_t both[800]; int bl = 0;
    memcpy(both + bl, save, (size_t)el); bl += el;
    memcpy(both + bl, enc2, (size_t)el2); bl += el2;
    got = feed_service(both, bl, dec[0], ol, key, 2);
    if(got != 2 || ol[0] != n || ol[1] != n2 ||
       memcmp(dec[0], frame, (size_t)n) != 0 ||
       memcmp(dec[0] + FX25_MAX_DATA, f2, (size_t)n2) != 0){
        printf("FAIL back-to-back with errors got=%d\n", got); fail = 1;
    } else printf("PASS back-to-back with errors\n");

    n = make_frame(frame, 220);
    fcs = crc16(frame, (uint16_t)n);
    memcpy(frame_fcs, frame, (size_t)n);
    frame_fcs[n] = (uint8_t)fcs; frame_fcs[n + 1] = (uint8_t)(fcs >> 8);
    el = fx25_encode(frame_fcs, (uint16_t)(n + 2), enc, sizeof enc);
    if(el != 0){ printf("FAIL oversized accepted\n"); fail = 1; }
    else printf("PASS oversized rejected for fallback\n");
    /* Every standard correlation tag is accepted by the receiver. */
    tg_init();
    uint8_t tagbuf[400];
    int check_sizes[] = { 20, 60, 140 };
    int check_tags[] = { 2, 5, 8 };
    for(int ci = 0; ci < 3; ci++){
        n = make_frame(frame, check_sizes[ci]);
        fcs = crc16(frame, (uint16_t)n);
        memcpy(frame_fcs, frame, (size_t)n);
        frame_fcs[n] = (uint8_t)fcs; frame_fcs[n + 1] = (uint8_t)(fcs >> 8);
        int r = fx25_encode(frame_fcs, (uint16_t)(n + 2), enc, sizeof enc);
        int t = tg_encode(frame_fcs, (uint16_t)(n + 2), check_tags[ci], tagbuf);
        if(r != t || memcmp(enc, tagbuf, (size_t)r) != 0){
            int di = -1;
            for(int q = 0; q < (r < t ? r : t); q++)
                if(enc[q] != tagbuf[q]){ di = q; break; }
            printf("FAIL test encoder mismatch tag %d r=%d t=%d diff=%d enc=%02x tg=%02x\n",
                   check_tags[ci], r, t, di, di >= 0 ? enc[di] : 0,
                   di >= 0 ? tagbuf[di] : 0);
            fail = 1;
        }
    }
    for(int ti = 0; ti < 11; ti++){
        int ok = 0;
        for(int sz = 2; sz <= 230 && !ok; sz++){
            n = make_frame(frame, sz);
            fcs = crc16(frame, (uint16_t)n);
            memcpy(frame_fcs, frame, (size_t)n);
            frame_fcs[n] = (uint8_t)fcs; frame_fcs[n + 1] = (uint8_t)(fcs >> 8);
            int elt = tg_encode(frame_fcs, (uint16_t)(n + 2), ti, tagbuf);
            if(elt <= 0) continue;
            got = feed_service(tagbuf, elt, dec[0], ol, key, 1);
            if(got != 1 || ol[0] != n || memcmp(dec[0], frame, (size_t)n) != 0){
                printf("FAIL tag %d decode got=%d len=%u/%d\n", ti, got, ol[0], n);
                fail = 1;
            }
            ok = 1;
        }
        if(!ok){ printf("FAIL tag %d no fitting frame\n", ti); fail = 1; }
    }
    if(!fail) printf("PASS all 11 tags RX\n");
    printf(fail ? "FAIL\n" : "ALL PASS\n");
    return fail ? 1 : 0;
}
