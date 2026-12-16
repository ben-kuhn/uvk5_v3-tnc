/* Host tests for the IL2P framing, using the example vectors from the IL2P
 * specification (the same vectors Dire Wolf's test suite pins).
 *
 *   cc -std=c99 -Wall -Wextra -DIL2P_TEST -I. il2p.c test/il2p_test.c -o /tmp/il2p_test && /tmp/il2p_test
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../il2p.h"

void il2p_test_scramble(const uint8_t *in, uint8_t *out, uint16_t len);
void il2p_test_descramble(uint8_t *b, uint16_t len);
void il2p_test_rs_encode(const uint8_t *d, uint16_t n, uint8_t ns, uint8_t *p);
int  il2p_test_rs_decode(uint8_t *b, uint16_t n, uint8_t ns);

static int failures;
#define CHECK(c) do{ if(!(c)){ printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); failures++; } }while(0)

static void hexdump(const char *tag, const uint8_t *p, int n){
    printf("%s:", tag);
    for(int i=0;i<n;i++) printf(" %02x", p[i]);
    printf("\n");
}

static int eqhex(const uint8_t *a, const uint8_t *b, int n){
    if(memcmp(a,b,n)){ hexdump("got ",a,n); hexdump("want",b,n); return 0; }
    return 1;
}

/* Specification example 2: UI frame, no information. */
static const uint8_t ex2[] = {
    0x86,0xa2,0x40,0x40,0x40,0x40,0x60, 0x96,0x96,0x68,0x90,0x8a,0x94,0x7f, 0x03,0xf0 };
static const uint8_t ex2_enc[] = {
    0x6a,0xea,0x9c,0xc2,0x01,0x11,0xfc,0x14,0x1f,0xda,0x6e,0xf2,0x53,0x91,0xbd };

/* Specification example 3: I frame with 9 information bytes. */
static const uint8_t ex3[] = {
    0x96,0x82,0x64,0x88,0x8a,0xae,0xe4, 0x96,0x96,0x68,0x90,0x8a,0x94,0x65,
    0xb8,0xcf, 0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38 };
static const uint8_t ex3_enc[] = {
    0x26,0x13,0x6d,0x02,0x8c,0xfe,0xfb,0xe8,0xaa,0x94,0x2d,0x6a,0x34,0x43,0x35,
    0x3c,0x69,0x9f,0x0c,0x75,0x5a,0x38,0xa1,0x7f,0xf3,0xfc };

static void test_scramble(void){
    static const uint8_t in[] = { 0x63,0xf1,0x40,0x40,0x40,0x00,0x6b,0x2b,0x54,0x28,0x25,0x2a,0x0f };
    static const uint8_t want[] = { 0x6a,0xea,0x9c,0xc2,0x01,0x11,0xfc,0x14,0x1f,0xda,0x6e,0xf2,0x53 };
    uint8_t out[sizeof in], back[sizeof in];
    il2p_test_scramble(in,out,sizeof in);
    CHECK(eqhex(out,want,sizeof want));
    memcpy(back,out,sizeof out);
    il2p_test_descramble(back,sizeof back);
    CHECK(eqhex(back,in,sizeof in));
}

static void test_rs(void){
    uint8_t d1[] = { 0x26,0x57,0x4d,0x57,0xf1,0x96,0xcc,0x85,0x42,0xe7,0x24,0xf7,0x2e };
    uint8_t d2[] = { 0x6a,0xea,0x9c,0xc2,0x01,0x11,0xfc,0x14,0x1f,0xda,0x6e,0xf2,0x53 };
    uint8_t p[16], blk[32];
    il2p_test_rs_encode(d1,13,2,p);
    CHECK(p[0]==0x8a && p[1]==0x97);
    il2p_test_rs_encode(d2,13,2,p);
    CHECK(p[0]==0x91 && p[1]==0xbd);

    /* correct one symbol, reject two */
    memcpy(blk,d1,13); blk[13]=0x8a; blk[14]=0x97;
    blk[0]='?';
    CHECK(il2p_test_rs_decode(blk,13,2)==1);
    CHECK(eqhex(blk,d1,13));
    memcpy(blk,d1,13); blk[13]=0x8a; blk[14]=0x97;
    blk[1]=0x00; blk[2]=0x00;
    CHECK(il2p_test_rs_decode(blk,13,2)<0);

    /* payload block: 16 parity, correct 8 errors, reject 9 */
    uint8_t data[239], code[255];
    for(int i=0;i<239;i++) data[i]=(uint8_t)(i*7+1);
    memcpy(code,data,239);
    il2p_test_rs_encode(data,239,16,code+239);
    memcpy(blk,code,0); /* unused */
    for(int n=1;n<=8;n++){
        memcpy(code,data,239);
        il2p_test_rs_encode(data,239,16,code+239);
        for(int i=0;i<n;i++) code[i*29] ^= (uint8_t)(0x40+i);
        CHECK(il2p_test_rs_decode(code,239,16)==n);
        CHECK(eqhex(code,data,239));
    }
    memcpy(code,data,239);
    il2p_test_rs_encode(data,239,16,code+239);
    for(int i=0;i<9;i++) code[i*23] ^= (uint8_t)(0x11+i);
    CHECK(il2p_test_rs_decode(code,239,16)<0);
}

static int roundtrip_ex(const uint8_t *f, uint16_t n, uint8_t fec, const uint8_t *want){
    uint8_t enc[IL2P_MAX_ENCODED], out[IL2P_MAX_ENCODED];
    uint16_t elen = il2p_encode(f,n,fec,enc,sizeof enc);
    if(!elen){ printf("encode failed n=%u fec=%u\n",n,fec); return 0; }
    il2p_rx_t rx; il2p_rx_reset(&rx);
    uint8_t buf[IL2P_MAX_ENCODED];
    for(uint16_t i=0;i<(uint16_t)elen*8u;i++){
        uint8_t bit=(uint8_t)((enc[i>>3]>>(7-(i&7)))&1u);
        uint16_t olen=0;
        if(il2p_rx_bit(&rx,bit,buf,sizeof buf,out,sizeof out,&olen)){
            if(olen!=n || memcmp(out,want,n)){ hexdump("decoded",out,olen); hexdump("expected",want,n); }
            return olen==n && memcmp(out,want,n)==0;
        }
    }
    printf("no frame out (n=%u fec=%u)\n",n,fec);
    return 0;
}

static int roundtrip(const uint8_t *f, uint16_t n, uint8_t fec){
    return roundtrip_ex(f, n, fec, f);
}

static void test_frames(void){
    uint8_t enc[IL2P_MAX_ENCODED];

    uint16_t n = il2p_encode(ex2,sizeof ex2,0,enc,sizeof enc);
    CHECK(n==3+sizeof ex2_enc);
    CHECK(eqhex(enc+3,ex2_enc,sizeof ex2_enc));

    n = il2p_encode(ex3,sizeof ex3,0,enc,sizeof enc);
    CHECK(n==3+sizeof ex3_enc);
    CHECK(eqhex(enc+3,ex3_enc,sizeof ex3_enc));

    static uint8_t ex2_resp[sizeof ex2];
    memcpy(ex2_resp, ex2, sizeof ex2);
    ex2_resp[13] |= 0x80;
    CHECK(roundtrip_ex(ex2,sizeof ex2,0,ex2_resp));
    CHECK(roundtrip_ex(ex2,sizeof ex2,1,ex2_resp));
    CHECK(roundtrip(ex3,sizeof ex3,0));
    CHECK(roundtrip(ex3,sizeof ex3,1));

    /* random-ish UI frames across block boundaries, both FEC plans */
    uint8_t f[330];
    for(uint16_t len=16;len<=300;len+=17){
        for(uint8_t i=0;i<14;i++) f[i]=(uint8_t)((i<6?'K':(i<13?'X':'0'))<<1);
        f[6]=0xE0; f[13]=0x61;               /* dest C=1, source C=0: command */
        f[14]=0x03; f[15]=0xF0;
        for(uint16_t i=16;i<len;i++) f[i]=(uint8_t)(i*13);
        CHECK(roundtrip(f,len,0));
        CHECK(roundtrip(f,len,1));
    }

    /* every payload size around the block splits */
    for(uint16_t info=0;info<=256;info++){
        uint16_t len=(uint16_t)(16+info);
        for(uint8_t i=0;i<14;i++) f[i]=(uint8_t)((i<6?'A':(i<13?'B':'1'))<<1);
        f[6]=0xE0; f[13]=0x61; f[14]=0x03; f[15]=0xF0;
        for(uint16_t i=0;i<info;i++) f[16+i]=(uint8_t)(i*31);
        if(!roundtrip(f,len,0) || !roundtrip(f,len,1)){
            printf("size %u failed\n",info); failures++; return;
        }
    }
}

static void test_errors(void){
    uint8_t enc[IL2P_MAX_ENCODED], out[IL2P_MAX_ENCODED], buf[IL2P_MAX_ENCODED];
    uint16_t n = il2p_encode(ex3,sizeof ex3,1,enc,sizeof enc);
    CHECK(n>0);
    /* one bad symbol in the header still decodes */
    uint8_t e2[IL2P_MAX_ENCODED]; memcpy(e2,enc,n); e2[3]^=0x55;
    il2p_rx_t rx; il2p_rx_reset(&rx);
    int got=0; uint16_t olen=0;
    for(uint16_t i=0;i<(uint16_t)n*8u;i++){
        uint8_t bit=(uint8_t)((e2[i>>3]>>(7-(i&7)))&1u);
        if(il2p_rx_bit(&rx,bit,buf,sizeof buf,out,sizeof out,&olen)) got=1;
    }
    CHECK(got && olen==sizeof ex3 && memcmp(out,ex3,sizeof ex3)==0);
}

static void test_inverted(void){
    uint8_t enc[IL2P_MAX_ENCODED], out[IL2P_MAX_ENCODED], buf[IL2P_MAX_ENCODED];
    uint16_t n = il2p_encode(ex3,sizeof ex3,1,enc,sizeof enc);
    CHECK(n>0);
    il2p_rx_t rx; il2p_rx_reset(&rx);
    int got=0; uint16_t olen=0;
    for(uint16_t i=0;i<(uint16_t)n*8u;i++){
        uint8_t bit=(uint8_t)(((enc[i>>3]>>(7-(i&7)))&1u)^1u);
        if(il2p_rx_bit(&rx,bit,buf,sizeof buf,out,sizeof out,&olen)) got=1;
    }
    CHECK(got && olen==sizeof ex3 && memcmp(out,ex3,sizeof ex3)==0);
}

static void test_max(void){
    /* Type 1: 1023 bytes of information is the 10-bit payload limit. */
    static uint8_t f1[16 + IL2P_MAX_PAYLOAD];
    for(uint8_t i=0;i<14;i++) f1[i]=(uint8_t)((i<6?'K':(i<13?'X':'0'))<<1);
    f1[6]=0xE0; f1[13]=0x61; f1[14]=0x03; f1[15]=0xF0;
    for(uint16_t i=0;i<IL2P_MAX_PAYLOAD;i++) f1[16+i]=(uint8_t)(i*37u);
    CHECK(roundtrip(f1,sizeof f1,0));
    CHECK(roundtrip(f1,sizeof f1,1));

    /* 1024 bytes of information is one byte beyond the 10-bit limit. */
    static uint8_t f2[16 + IL2P_MAX_PAYLOAD + 1];
    memcpy(f2,f1,sizeof f1);
    f2[sizeof f2 - 1] = 0x5A;
    static uint8_t enc[IL2P_MAX_ENCODED];
    CHECK(il2p_encode(f2,sizeof f2,1,enc,sizeof enc)==0);

    /* Type 0 fallback: 1023 bytes total, forced by a digipeater address. */
    static uint8_t f0[IL2P_MAX_PAYLOAD];
    for(uint8_t i=0;i<21;i++) f0[i]=(uint8_t)((i<6?'A':(i<13?'B':(i<20?'C':'1')))<<1);
    f0[6]=0x60; f0[13]=0x60; f0[20]=0x61; f0[21]=0x03; f0[22]=0xF0;
    for(uint16_t i=23;i<sizeof f0;i++) f0[i]=(uint8_t)(i*19u);
    CHECK(roundtrip(f0,sizeof f0,0));
    CHECK(roundtrip(f0,sizeof f0,1));
}

static void test_type0_fallback(void){
    /* Frames that cannot be represented as type 1 must fall back to type 0,
     * not be dropped: SABME, unknown PIDs, and short type-0 payloads. */
    static uint8_t sabme[15];
    for(uint8_t i=0;i<14;i++) sabme[i]=(uint8_t)((i<6?'K':(i<13?'X':'0'))<<1);
    sabme[6]=0xE0; sabme[13]=0x61; sabme[14]=0x6F;   /* SABME */
    CHECK(roundtrip(sabme,sizeof sabme,0));
    CHECK(roundtrip(sabme,sizeof sabme,1));

    static const uint8_t b2[] = { 0xFF, 0x0D };       /* Winlink B2 terminator */
    CHECK(roundtrip(b2,sizeof b2,1));

    static uint8_t unknown_pid[16];
    for(uint8_t i=0;i<14;i++) unknown_pid[i]=(uint8_t)((i<6?'K':(i<13?'X':'0'))<<1);
    unknown_pid[6]=0xE0; unknown_pid[13]=0x61;
    unknown_pid[14]=0x03; unknown_pid[15]=0xBB;
    CHECK(roundtrip(unknown_pid,sizeof unknown_pid,1));
}

int main(void){
    test_scramble();
    test_rs();
    test_frames();
    test_errors();
    test_inverted();
    test_max();
    test_type0_fallback();
    if(failures){ printf("%d FAILURES\n",failures); return 1; }
    printf("il2p: all tests passed\n");
    return 0;
}
