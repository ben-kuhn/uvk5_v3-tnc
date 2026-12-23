/* Copyright 2023 Dual Tachyon
 * https://github.com/DualTachyon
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
 */

#include "driver/system.h"
#include "driver/systick.h"
#include "py32f071_ll_bus.h"

void SYSTEM_DelayMs(uint32_t Delay)
{
    SYSTICK_DelayUs(Delay * 1000);
}

void SYSTEM_ConfigureClocks(void)
{
}

/* Trim the HSI/PLL48M clock against the USB host's 1 ms SOF.  The PY32F071
 * HSI is an RC oscillator whose untrimmed output can be off by ~0.5 %, too
 * much for 1200-baud packet timing over a 1 KiB frame (and it also biases the
 * TNC sampler).  CTC defaults are for 48 MHz PLL48M / 1 ms USBD_SOF:
 * RLVALUE=0xBB7F (48,000 counts), CKLIM=0x22 (0.07 % tolerance).  Auto-trim
 * only runs while a USB host is attached; without SOF the last trim stays. */
void SYSTEM_InitUsbClockTrim(void)
{
#if defined(ENABLE_USB)
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_CTC);
    CTC->CTL0 &= ~(CTC_CTL0_AUTOTRIM | CTC_CTL0_CNTEN);
    CTC->CTL1 = 0x2022BB7Fu;       /* USBD_SOF, div 1, rising, default limit */
    CTC->CTL0 |= CTC_CTL0_AUTOTRIM;
    CTC->CTL0 |= CTC_CTL0_CNTEN;
#endif
}
