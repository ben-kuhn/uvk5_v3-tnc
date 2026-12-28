/* IL2P (Improved Layer 2 Protocol) for the KISS TNC.
 *
 * Encodes and decodes the on-air framing described in the IL2P specification
 * draft v0.6, with the deployed-format details needed to interoperate with
 * Dire Wolf, NinoTNC and other IL2P TNCs:
 *
 *   preamble 0x55 (alternating bits) | sync F1 5E 48 | 13-byte header + 2
 *   Reed-Solomon parity | payload blocks, each scrambled and protected by
 *   Reed-Solomon parity.
 *
 * Bits are sent MSB first and are NOT differentially encoded (no NRZI).
 * Reed-Solomon is GF(256), polynomial 0x11D, first root zero: 2 parity
 * symbols on the header, 16 per payload block at maximum FEC, or the
 * variable 2/4/6/8 of the legacy baseline plan.
 *
 * The host still speaks KISS/AX.25; this module translates on air.
 *
 * Licensed under the Apache License, Version 2.0.
 */
#ifndef IL2P_H
#define IL2P_H

#include <stdint.h>
#include <stdbool.h>

#define IL2P_SYNC_LEN    3
#define IL2P_HDR_LEN     13
#define IL2P_HDR_PARITY  2
#define IL2P_HDR_CODE    (IL2P_HDR_LEN + IL2P_HDR_PARITY)
#define IL2P_MAX_PAYLOAD 1023
/* Worst-case max-FEC frame for a 1023-byte payload:
 * 3 sync + 15 header + 1023 payload + 5 blocks * 16 parity = 1121 bytes.
 * 1124 leaves 3 bytes of slack and equals the TNC frame buffer size so the
 * two share one workspace buffer. */
#define IL2P_MAX_ENCODED 1124

/* Encode an AX.25 frame (addresses..info, no FCS) into IL2P bytes including
 * the sync word.  max_fec: 1 = 16 parity symbols per block (Dire Wolf's
 * default), 0 = legacy baseline plan.  Returns the encoded length, or 0 when
 * the frame does not fit or cannot be represented. */
uint16_t il2p_encode(const uint8_t *ax25, uint16_t len, uint8_t max_fec,
                     uint8_t *out, uint16_t outmax);

/* Streaming receiver.  buf/cap hold the encoded bytes after the sync word;
 * out/outlen receive the AX.25 frame when a complete one is decoded. */
typedef struct {
    uint32_t sync;
    uint32_t sync_inv;      /* the same shift register for inverted audio     */
    uint16_t n;             /* bytes collected in buf                        */
    uint16_t need;          /* total bytes expected once the header is known  */
    uint16_t payload_len;
    uint8_t  state;         /* 0 hunt, 1 header, 2 payload                    */
    uint8_t  nbits;
    uint8_t  byte;
    uint8_t  max_fec;
    uint8_t  inv;           /* this frame's audio polarity is inverted        */
    uint8_t  hdr_out;       /* AX.25 header bytes in front of the payload     */
    uint8_t  hdr[IL2P_HDR_LEN];
    uint8_t  nblocks, bsmall, blarge, nlarge, nsmall, npar;
    uint8_t  syn[16];       /* running syndromes for the current payload block */
    uint16_t blkrem;        /* bytes remaining in the current payload block    */
    uint8_t  blk_idx, blk_total;
    uint8_t  blk_bad;       /* bit i: payload block i had nonzero syndromes */
    bool     payload_clean; /* every completed payload block had zero syndromes */
} il2p_rx_t;

void il2p_rx_reset(il2p_rx_t *r);

/* Feed one bit.  Returns 1 when a complete AX.25 frame is in out/outlen. */
int il2p_rx_bit(il2p_rx_t *r, uint8_t bit, uint8_t *buf, uint16_t cap,
                uint8_t *out, uint16_t outcap, uint16_t *outlen);

#endif
