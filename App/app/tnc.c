/* Built-in KISS TNC: resident app_api_t for the proven overlay TNC code.
 *
 * The demodulator/modulator/KISS app (apps/kisstnc/kisstnc_app.c) needs no
 * change: it talks to the radio only through app_api_t.  The overlay loader
 * implemented that table on top of the firmware for a 4 KiB blob; here the
 * same calls go straight to the firmware, so the app runs from flash with the
 * normal stack. The 4 KiB external-flash sector cache is lent to the app for
 * its three FRAME_MAX slicer buffers while it runs; the USB ring stays at 1 KiB.
 */
#include <string.h>
#include "tnc.h"
#include "apps/app_api.h"
#include "apps/kisstnc/kisstnc_app.h"
#include "driver/st7565.h"
#include "driver/keyboard.h"
#include "driver/system.h"
#include "driver/backlight.h"
#include "driver/bk4819.h"
#include "driver/bk4819-regs.h"
#include "driver/vcp.h"
#include "app/uart.h"
#include "scheduler.h"
#include "radio.h"
#include "audio.h"
#include "helper/battery.h"
#include "frequencies.h"
#include "settings.h"
#include "misc.h"
#include "ui/helper.h"
#include "ui/ui.h"
#include "ui/battery.h"
#include "bitmaps.h"
#include "driver/py25q16.h"

extern void app_main(const app_api_t *api);

extern const uint8_t tnc_assets[];
extern const uint16_t tnc_assets_len;

_Static_assert((VCP_RX_BUF_SIZE & (VCP_RX_BUF_SIZE - 1u)) == 0u,
               "the KISS ring size must be a power of two");

/* ---- serial: the USB VCP port, owned by the app while it runs ---- */
static bool     s_claimed;
static uint32_t s_read_total;
static uint8_t  s_evt;
static uint8_t *s_rx_buf;
static uint32_t s_rx_size;
static uint16_t s_rx_mask;

static void s_ring_fatal(void)
{
    __disable_irq();
    NVIC_SystemReset();
    for (;;) { }
}

/* Point the USB CDC ring at a new buffer. The IRQ is masked so the ISR cannot
 * copy a packet into the old buffer after the indexes are reset. A non-NULL
 * read_pointer enables endpoint backpressure for the TNC; NULL restores the
 * command parser's always-rearm behavior and resumes a paused OUT endpoint. */
static void s_set_ring(uint8_t *buf, uint32_t size, volatile uint16_t *read_pointer)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (!VCP_SetRxBuffer(buf, size) ||
        VCP_RxData() != buf || VCP_RxSize() != size)
    {
        __set_PRIMASK(primask);
        s_ring_fatal();
    }
    VCP_RxBufPointer = 0;
    VCP_ReadIndex    = 0;
    cdc_acm_rx_total = 0;
    s_read_total     = 0;
    VCP_SetRxFlowControl(read_pointer);
    s_rx_buf         = VCP_RxData();
    s_rx_size        = VCP_RxSize();
    s_rx_mask        = VCP_RxMask();
    __COMPILER_BARRIER();
    __set_PRIMASK(primask);
}

static void s_flush(void)
{
    if (!s_rx_buf)
        return;
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    VCP_ReadIndex = (uint16_t)(VCP_RxBufPointer & s_rx_mask);
    s_read_total  = cdc_acm_rx_total;
    VCP_RxResume();
    __set_PRIMASK(primask);
}

static bool s_claim(uint8_t port)
{
    if (port != APP_SERIAL_USB)
        return false;
    if (!s_claimed) {
        s_claimed = true;
        s_evt = 0;
        s_flush();
    }
    return true;
}

static uint16_t s_read(uint8_t port, void *buf, uint16_t len)
{
    if (!s_claim(port) || !s_rx_buf)
        return 0;
    if (cdc_acm_rx_total - s_read_total >= s_rx_size) {
        s_flush();
        s_evt |= APP_SERIAL_LOST;
    }
    const uint16_t w = (uint16_t)(VCP_RxBufPointer & s_rx_mask);
    __COMPILER_BARRIER();                 /* ISR-filled ring: read after w */
    uint16_t r = (uint16_t)(VCP_ReadIndex & s_rx_mask);
    uint8_t *p = buf;
    uint16_t n = 0;
    while (n < len && r != w) {
        p[n++] = s_rx_buf[r];
        r = (uint16_t)((r + 1u) & s_rx_mask);
    }
    VCP_ReadIndex = r;
    s_read_total += n;
    if (n)
        VCP_RxResume();
    return n;
}

static bool s_write(uint8_t port, const void *buf, uint16_t len)
{
    if (!s_claim(port))
        return false;
    if (!buf && !len) {                   /* cancel an in-flight transfer */
        cdc_acm_cancel_send();
        return true;
    }
    if (!dtr_enable || !len)
        return dtr_enable;
    if (ep_tx_busy_flag)
        return false;                     /* busy: caller retries next sample */
    return cdc_acm_start_send(buf, len);
}

static uint8_t s_ctl(uint8_t port, uint32_t baud)
{
    (void)baud;
    if (!s_claim(port))
        return 0;
    uint8_t st = APP_SERIAL_OK | s_evt;
    s_evt = 0;
    if (dtr_enable)
        st |= APP_SERIAL_HOST;
    if (ep_tx_busy_flag)
        st |= APP_SERIAL_TX_BUSY;
    static uint8_t last_enum;
    const uint8_t c = cdc_acm_config_count;
    if (c != last_enum) {
        last_enum = c;
        st |= APP_SERIAL_ENUM;
    }
    return st;
}

/* ---- time, random, config, assets ---- */
static uint32_t s_ticks(void) { return SCHEDULER_GetTick10ms() * 10u; }

static uint32_t s_rng = 0x2545F491u;
static uint32_t s_rand(void)
{
    uint32_t x = s_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return s_rng = x;
}

static uint8_t s_cfg[2];                  /* speaker, magic: session-lived */

static void s_cfg_load(uint8_t *buf, uint8_t len)
{
    for (uint8_t i = 0; i < len && i < sizeof s_cfg; i++)
        buf[i] = s_cfg[i];
}

static void s_cfg_save(const uint8_t *buf, uint8_t len)
{
    for (uint8_t i = 0; i < len && i < sizeof s_cfg; i++)
        s_cfg[i] = buf[i];
}

static uint32_t s_rx_freq(void) { return gRxVfo->pRX->Frequency; }

static int16_t s_rssi(void) { return (int16_t)(BK4819_GetRSSI_dBm() + dBmCorrTable[gRxVfo->Band]); }

static void s_battery_icon(void)
{
    UI_DrawBattery(gStatusLine + (LCD_WIDTH - (uint8_t)sizeof(BITMAP_BatteryLevel1)),
                   gBatteryDisplayLevel, (uint8_t)gLowBatteryBlink);
}

static void s_boot_callsign(char *buf, uint8_t len)
{
    char raw[12]; uint8_t n = 0;
    PY25Q16_ReadBuffer(SETTINGS_BOOT_MESSAGE_LINE1_ADDR, raw, sizeof(raw));
    for (uint8_t i = 0; i < sizeof(raw) && (uint8_t)(n + 1) < len; i++) {
        char c = raw[i];
        if (c == '\0' || (uint8_t)c == 0xFFu) break;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/') buf[n++] = c;
    }
    buf[n] = '\0';
}

static uint16_t s_asset(uint16_t off, void *buf, uint16_t len)
{
    if (off >= tnc_assets_len)
        return 0;
    if (len > (uint16_t)(tnc_assets_len - off))
        len = (uint16_t)(tnc_assets_len - off);
    memcpy(buf, tnc_assets + off, len);
    return len;
}

/* ---- radio ---- */
static uint8_t s_key(void) { return (uint8_t)KEYBOARD_GetKey(); }

static void s_bk_write(uint8_t reg, uint16_t v)
{
    BK4819_WriteRegister((BK4819_REGISTER_t)reg, v);
}

static void s_set_af(uint8_t mode) { BK4819_SetAF((BK4819_AF_Type_t)mode); }

static void s_audio_path(bool on)
{
    if (on) AUDIO_AudioPathOn();
    else    AUDIO_AudioPathOff();
}

static uint8_t s_tx_state(void)
{
    if (TX_freq_check(gTxVfo->pTX->Frequency) != 0 && gTxVfo->TX_LOCK)
        return 1;                          /* TX disabled on this VFO */
    if (gBatteryDisplayLevel == 0)
        return 2;                          /* battery low */
    if (gBatteryDisplayLevel > 6)
        return 3;                          /* voltage high (charging at full) */
    if (gTxVfo->Modulation != MODULATION_FM)
        return 1;
    return 0;
}

static void s_tx_tone(uint16_t hz) { BK4819_TransmitTone(false, hz); }
static void s_tx_mute(bool on)
{
    if (on) BK4819_EnterTxMute();
    else    BK4819_ExitTxMute();
}
static void s_tx_end(void)
{
    BK4819_ToggleGpioOut(BK4819_GPIO1_PIN29_PA_ENABLE, false);
    RADIO_SetupRegisters(true);
}

static const app_api_t tnc_api = {
    .abi_major        = APP_ABI_MAJOR,
    .api_level        = APP_API_LEVEL,
    .api_size         = sizeof(app_api_t),
    .fb               = gFrameBuffer,
    .display_clear    = UI_DisplayClear,
    .status_clear     = UI_StatusClear,
    .print_normal     = UI_PrintStringSmallNormal,
    .print_inverse    = GUI_DisplaySmallestInverse,
    .blit_full        = ST7565_BlitFullScreen,
    .blit_status      = ST7565_BlitStatusLine,
    .get_key          = s_key,
    .delay_ms         = SYSTEM_DelayMs,
    .bk_write         = s_bk_write,
    .set_af           = s_set_af,
    .audio_path       = s_audio_path,
    .rx_freq          = s_rx_freq,
    .rssi_dbm         = s_rssi,
    .draw_battery     = s_battery_icon,
    .boot_callsign    = s_boot_callsign,
    .cfg_load         = s_cfg_load,
    .cfg_save         = s_cfg_save,
    .backlight_on     = BACKLIGHT_TurnOn,
    .backlight_update = BACKLIGHT_Update,
    .status_line      = gStatusLine,
    .tx_state         = s_tx_state,
    .tx_set_params    = RADIO_SetTxParameters,
    .tx_tone          = s_tx_tone,
    .tx_mute          = s_tx_mute,
    .tx_end           = s_tx_end,
    .ticks_ms         = s_ticks,
    .rand32           = s_rand,
    .asset_read       = s_asset,
    .serial_read      = s_read,
    .serial_write     = s_write,
    .serial_ctl       = s_ctl,
};

void APP_RunKissTnc(void)
{
    BACKLIGHT_UpdateTickless();
    BACKLIGHT_TurnOn();

    const uint8_t saved_rx_vfo = gEeprom.RX_VFO;
    VFO_Info_t *const saved_rx  = gRxVfo;
    VFO_Info_t *const saved_tx  = gTxVfo;
    VFO_Info_t *const saved_cur = gCurrentVfo;

    gEeprom.RX_VFO = gEeprom.TX_VFO;
    gRxVfo = gTxVfo;
    gCurrentVfo = gTxVfo;
    RADIO_SetupRegisters(true);

    s_claimed = false;
    (void)KEYBOARD_GetKey();              /* absorb the key that launched us */

    /* Borrow the flash sector cache for the app's three FRAME_MAX slicer
     * buffers. The flash driver refuses (resets) any write to it until
     * Release, and Release invalidates the cache so the next settings write
     * re-reads its sector. The USB ring stays the normal 1 KiB VCP buffer. */
    uint32_t work_size;
    uint8_t *work = PY25Q16_BorrowSectorCache(&work_size);
    tnc_set_work_buffer(work, work_size);
    VCP_QuarantineRx(0);
    s_set_ring(VCP_RxBuf, sizeof(VCP_RxBuf), &VCP_ReadIndex);

    app_main(&tnc_api);

    /* Disable endpoint backpressure, discard KISS leftovers and stop using the
     * flash cache before the main loop can save settings again. Quarantine
     * briefly so bytes the host still has in flight cannot reach the command
     * parser as a bogus command. */
    s_set_ring(VCP_RxBuf, sizeof(VCP_RxBuf), NULL);
    VCP_QuarantineRx(100u);
    tnc_set_work_buffer(NULL, 0);
    PY25Q16_ReleaseSectorCache();

    /* The app owned the keyboard and consumed the F key's release, so the
     * main loop's GENERIC_Key_F() never toggled the function latch off.
     * Without this, F+ shortcuts stay latched dead until a power cycle. */
    gWasFKeyPressed = false;
    gKeyInputCountdown = 0;
    gUpdateDisplay = true;

    /* s_set_ring() already dropped whatever the app left unread. */
    gEeprom.RX_VFO = saved_rx_vfo;
    gRxVfo = saved_rx;
    gTxVfo = saved_tx;
    gCurrentVfo = saved_cur;
    RADIO_SetupRegisters(true);
    gRequestDisplayScreen = DISPLAY_MAIN;
}
