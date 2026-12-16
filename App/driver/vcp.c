/* Copyright 2025 muzkr https://github.com/muzkr
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 *     Unless required by applicable law or agreed to in writing, software
 *     distributed under the License is distributed on an "AS IS" BASIS,
 *     WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *     See the License for the specific language governing permissions and
 *     limitations under the License.
 *
 */

#include "driver/vcp.h"
#include "usb_config.h"
#include "py32f071_ll_bus.h"

#ifdef ENABLE_FEAT_F4HWN_K5VIEWER
#include "driver/keyboard.h"
#endif
#if defined(ENABLE_KISSTNC)
#include "scheduler.h"
extern volatile uint16_t VCP_ReadIndex;   /* app/uart.c: command parser read index */
#endif

uint8_t VCP_RxBuf[VCP_RX_BUF_SIZE];
volatile uint32_t VCP_RxBufPointer = 0;

void VCP_Init()
{
    LL_APB1_GRP2_EnableClock(LL_APB1_GRP2_PERIPH_SYSCFG);
    LL_IOP_GRP1_EnableClock(LL_IOP_GRP1_PERIPH_GPIOA); // PA12:11
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_USBD);

    cdc_acm_rx_buf_t rx_buf = {
        .buf = VCP_RxBuf,
        .size = sizeof(VCP_RxBuf),
        .write_pointer = &VCP_RxBufPointer,
        .read_pointer = NULL,
    };
    cdc_acm_init(rx_buf);

    NVIC_SetPriority(USBD_IRQn, 3);
    NVIC_EnableIRQ(USBD_IRQn);
}

/* The ring size must be a power of two and fit the TNC's uint16_t mask. */
bool VCP_SetRxBuffer(uint8_t *buf, uint32_t size)
{
    if (!buf || size < 2u || size > 0x10000u || (size & (size - 1u)))
        return false;
    cdc_acm_set_rx_buffer(buf, size);
    return true;
}

uint8_t *VCP_RxData(void)
{
    return cdc_acm_get_rx_buffer();
}

uint32_t VCP_RxSize(void)
{
    return cdc_acm_get_rx_buffer_size();
}

uint16_t VCP_RxMask(void)
{
    return (uint16_t)(VCP_RxSize() - 1u);
}

void VCP_SetRxFlowControl(volatile uint16_t *read_pointer)
{
    cdc_acm_set_rx_flow_control(read_pointer);
}

void VCP_RxResume(void)
{
    cdc_acm_rx_resume();
}

#if defined(ENABLE_KISSTNC)
static volatile bool     vcp_quarantining;
static volatile uint32_t vcp_quarantine_until;

/* Drop host bytes for a short interval after the TNC exits: the host may
 * still be streaming KISS frames that would otherwise reach the command
 * parser. ms == 0 cancels an earlier quarantine (entering the TNC). */
void VCP_QuarantineRx(uint32_t ms)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    VCP_RxBufPointer = 0;
    VCP_ReadIndex    = 0;
    cdc_acm_rx_total = 0;
    if (ms) {
        vcp_quarantine_until = SCHEDULER_GetTick10ms() + (ms + 9u) / 10u;
        vcp_quarantining = true;
    } else {
        vcp_quarantining = false;
    }
    __set_PRIMASK(primask);
}

bool VCP_RxQuarantined(void)
{
    if (!vcp_quarantining)
        return false;
    const uint32_t now = SCHEDULER_GetTick10ms();
    if ((int32_t)(vcp_quarantine_until - now) > 0) {
        /* Discard everything received so far; keep the ring from lapping. */
        VCP_ReadIndex = (uint16_t)(VCP_RxBufPointer & (VCP_RX_BUF_SIZE - 1u));
        return true;
    }
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (vcp_quarantining) {
        VCP_RxBufPointer = 0;
        VCP_ReadIndex    = 0;
        cdc_acm_rx_total = 0;
        vcp_quarantining = false;
    }
    __set_PRIMASK(primask);
    return false;
}
#endif

#ifdef ENABLE_FEAT_F4HWN_K5VIEWER
static uint8_t      k5v_read_ptr = 0;
static ParseState_t k5v_state    = STATE_IDLE;

/* Skip what arrived while an overlay app owned the port (its serial data is
 * no K5Viewer traffic) and restart the parser from a clean state. */
void VCP_K5ViewerSync(void)
{
    k5v_read_ptr = (uint8_t)VCP_RxBufPointer;
    k5v_state    = STATE_IDLE;
}

bool VCP_K5ViewerPing(void)
{
    // State machine for parsing incoming packets:
    //   Keepalive:       0x55 0xAA 0x00 0x00    → viewer alive, no extensions
    //   Feature keepalive (ENABLE_FEAT_F4HWN_RXTX_LOG_K5VIEWER builds only):
    //                    0x55 0xAA 0x05 <flags> → viewer alive, extensions enabled
    //                    flags bit 0 = RF log stream
    //                    flags bit 1 = paged RF log history
    //                    flags bit 7 = restart RF log synchronization
    //   Short key press: 0xAA 0x55 0x03 <key>   → inject short press
    //   Long key press:  0xAA 0x55 0x04 <key>   → inject long press
    //
    // State transitions:
    //   IDLE  → 0x55 → KA_1
    //   KA_1  → 0xAA → KA_2       (else IDLE)
    //   KA_2  → 0x00 → KA_3       (else 0x05 → KA_FEATURE, else IDLE)
    //   KA_3  → 0x00 → keepalive OK, clear extensions, IDLE
    //   KA_FEATURE → <flags> → keepalive OK, set extensions, IDLE
    //
    //   IDLE   → 0xAA → KEY_1
    //   KEY_1  → 0x55 → KEY_2     (else IDLE)
    //   KEY_2  → 0x03 → KEY_3     (short press, else check long)
    //   KEY_2  → 0x04 → KEY_3L    (long press, else IDLE)
    //   KEY_3  → <b>  → KEYBOARD_InjectKey(b, false), IDLE
    //   KEY_3L → <b>  → KEYBOARD_InjectKey(b, true), IDLE

    uint8_t  read_ptr  = k5v_read_ptr;
    bool     connected = false;
    uint8_t  write_ptr = VCP_RxBufPointer;  // snapshot once — ISR may update concurrently

    // Cap bytes processed per call to VCP_RX_BUF_SIZE.
    // Prevents unbounded loop if the ISR write pointer laps read_ptr
    // (buffer overflow / corrupted state), which would freeze the firmware.
    uint32_t processed = 0;

    while (read_ptr != write_ptr && processed < VCP_RX_BUF_SIZE)
    {
        uint8_t b = VCP_RxBuf[read_ptr];

        read_ptr++;
        if (read_ptr >= VCP_RX_BUF_SIZE)
            read_ptr = 0;
        processed++;

        if(KEYBOARD_ProcessProtocolByte(&k5v_state, b))
            connected = true;
    }

    k5v_read_ptr = read_ptr;
    return connected;
}
#endif // ENABLE_FEAT_F4HWN_K5VIEWER
