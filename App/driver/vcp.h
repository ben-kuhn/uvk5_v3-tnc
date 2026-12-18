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

#ifndef _DRIVER_VCP_H
#define _DRIVER_VCP_H

#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include "usb_config.h"

/* Default ring, used by the command parser/CHIRP and when the TNC is not
 * running. The TNC build uses a 1 KiB ring with CDC OUT endpoint backpressure
 * while the app runs; every non-TNC build keeps the original 256-byte ring
 * (the overlay-app ABI and its uint8_t indexes assume it). */
#if defined(ENABLE_KISSTNC)
#define VCP_RX_BUF_SIZE 1024
#else
#define VCP_RX_BUF_SIZE 256
#endif

extern uint8_t VCP_RxBuf[VCP_RX_BUF_SIZE];
extern volatile uint32_t VCP_RxBufPointer;

void VCP_Init();

/* Ring setup for the resident TNC. Call VCP_SetRxBuffer with the USB IRQ
 * masked, then reset the write/read indexes in the same critical section.
 * VCP_SetRxFlowControl enables endpoint backpressure: when the ring has no
 * room for another USB staging packet the OUT endpoint stops re-arming and
 * the host is NAKed until the consumer calls VCP_RxResume() after advancing
 * the read pointer. NULL restores always-rearm behavior. */
bool VCP_SetRxBuffer(uint8_t *buf, uint32_t size);
uint8_t *VCP_RxData(void);
uint32_t VCP_RxSize(void);
uint16_t VCP_RxMask(void);
void VCP_SetRxFlowControl(volatile uint16_t *read_pointer);
void VCP_RxResume(void);
#if defined(ENABLE_KISSTNC)
void VCP_QuarantineRx(uint32_t ms);
bool VCP_RxQuarantined(void);
#endif

#ifdef ENABLE_FEAT_F4HWN_K5VIEWER
bool VCP_K5ViewerPing(void);
void VCP_K5ViewerSync(void);
#endif

static inline void VCP_Send(const uint8_t *Buf, uint32_t Size)
{
    cdc_acm_data_send_with_dtr(Buf, Size);
}

static inline void VCP_SendStr(const char *Str)
{
    if (Str)
    {
        cdc_acm_data_send_with_dtr((const uint8_t *)Str, strlen(Str));
    }
}

static inline void VCP_SendAsync(const uint8_t *Buf, uint32_t Size)
{
    cdc_acm_data_send_with_dtr_async(Buf, Size);
}

#endif // _DRIVER_VCP_H
