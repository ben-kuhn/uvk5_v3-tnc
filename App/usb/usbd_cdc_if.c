#include "usbd_core.h"
#include "usbd_cdc.h"

/*!< endpoint address */
#define CDC_IN_EP  0x81
#define CDC_OUT_EP 0x02
#define CDC_INT_EP 0x83

#define USBD_VID           0x36b7
#define USBD_PID           0xFFFF
#define USBD_MAX_POWER     100
#define USBD_LANGID_STRING 1033

/*!< config descriptor size */
#define USB_CONFIG_SIZE (9 + CDC_ACM_DESCRIPTOR_LEN)

uint8_t dma_in_ep_idx  = (CDC_IN_EP & 0x7f);
uint8_t dma_out_ep_idx = CDC_OUT_EP;

/*!< global descriptor */
static const uint8_t cdc_descriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0xEF, 0x02, 0x01, USBD_VID, USBD_PID, 0x0100, 0x01),
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, 0x02, 0x01, USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),
    CDC_ACM_DESCRIPTOR_INIT(0x00, CDC_INT_EP, CDC_OUT_EP, CDC_IN_EP, 0x02),
    ///////////////////////////////////////
    /// string0 descriptor
    ///////////////////////////////////////
    USB_LANGID_INIT(USBD_LANGID_STRING),
    ///////////////////////////////////////
    /// string1 descriptor
    ///////////////////////////////////////
    0x0A,                       /* bLength */
    USB_DESCRIPTOR_TYPE_STRING, /* bDescriptorType */
    'P', 0x00,                  /* wcChar0 */
    'U', 0x00,                  /* wcChar1 */
    'Y', 0x00,                  /* wcChar2 */
    'A', 0x00,                  /* wcChar3 */
    ///////////////////////////////////////
    /// string2 descriptor
    ///////////////////////////////////////
    0x1C,                       /* bLength */
    USB_DESCRIPTOR_TYPE_STRING, /* bDescriptorType */
    'P', 0x00,                  /* wcChar0 */
    'U', 0x00,                  /* wcChar1 */
    'Y', 0x00,                  /* wcChar2 */
    'A', 0x00,                  /* wcChar3 */
    ' ', 0x00,                  /* wcChar4 */
    'C', 0x00,                  /* wcChar5 */
    'D', 0x00,                  /* wcChar6 */
    'C', 0x00,                  /* wcChar7 */
    ' ', 0x00,                  /* wcChar8 */
    'D', 0x00,                  /* wcChar9 */
    'E', 0x00,                  /* wcChar10 */
    'M', 0x00,                  /* wcChar11 */
    'O', 0x00,                  /* wcChar12 */
    ///////////////////////////////////////
    /// string3 descriptor
    ///////////////////////////////////////
    0x16,                       /* bLength */
    USB_DESCRIPTOR_TYPE_STRING, /* bDescriptorType */
    '2', 0x00,                  /* wcChar0 */
    '0', 0x00,                  /* wcChar1 */
    '2', 0x00,                  /* wcChar2 */
    '2', 0x00,                  /* wcChar3 */
    '1', 0x00,                  /* wcChar4 */
    '2', 0x00,                  /* wcChar5 */
    '3', 0x00,                  /* wcChar6 */
    '4', 0x00,                  /* wcChar7 */
    '5', 0x00,                  /* wcChar8 */
    '6', 0x00,                  /* wcChar9 */
#ifdef CONFIG_USB_HS
    ///////////////////////////////////////
    /// device qualifier descriptor
    ///////////////////////////////////////
    0x0a,
    USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER,
    0x00,
    0x02,
    0x00,
    0x00,
    0x00,
    0x40,
    0x01,
    0x00,
#endif
    0x00
};

USB_MEM_ALIGNX uint8_t read_buffer[128];
// USB_MEM_ALIGNX uint8_t write_buffer[4];

static cdc_acm_rx_buf_t client_rx_buf = {0};
static volatile bool cdc_rx_armed = false;

#if defined(ENABLE_FEAT_F4HWN_OVERLAY_APPS) || defined(ENABLE_KISSTNC)
/* Bytes received since boot (overlay apps detect a lapped ring with it) and
 * host configurations since boot (each enumeration counts one). */
volatile uint32_t cdc_acm_rx_total = 0;
volatile uint8_t  cdc_acm_config_count = 0;
#endif

volatile bool ep_tx_busy_flag = false;

#ifdef CONFIG_USB_HS
#define CDC_MAX_MPS 512
#else
#define CDC_MAX_MPS 64
#endif

/* True when the RX ring has room for another staging packet. With a read
 * pointer configured, keep at least one byte free so equal read/write
 * positions unambiguously mean empty, never full. The ring size is a power of
 * two (VCP_SetRxBuffer enforces it). */
static bool cdc_rx_can_arm(void)
{
    cdc_acm_rx_buf_t *rx_buf = &client_rx_buf;
    if (!rx_buf->buf || !rx_buf->write_pointer)
        return true;                      /* no ring yet: preserve legacy rearm */
    if (rx_buf->size < 2u || !rx_buf->read_pointer)
        return true;                      /* flow control not configured */
    if (rx_buf->size & (rx_buf->size - 1u))
        return true;                      /* non-power-of-two: cannot mask */

    const uint32_t mask = rx_buf->size - 1u;
    const uint32_t w = *rx_buf->write_pointer & mask;
    const uint32_t r = (uint32_t)(*rx_buf->read_pointer) & mask;
    const uint32_t used = (w - r) & mask;
    return (rx_buf->size - used) > sizeof(read_buffer);
}

/* Arm the next OUT transfer if the ring has room. Otherwise leave the
 * completed packet's OPR set: the USB peripheral NAKs the host until
 * cdc_acm_rx_resume() has room again. Called from the USB ISR or with the USB
 * IRQ masked. */
static void cdc_rx_arm(void)
{
    cdc_rx_armed = false;
    if (!cdc_rx_can_arm())
        return;
    if (usbd_ep_start_read(CDC_OUT_EP, read_buffer, sizeof(read_buffer)) == 0)
        cdc_rx_armed = true;
}

void usbd_configure_done_callback(void)
{
#if defined(ENABLE_FEAT_F4HWN_OVERLAY_APPS) || defined(ENABLE_KISSTNC)
    cdc_acm_config_count++;
#endif
    /* setup first out ep read transfer (or wait for the consumer if full) */
    cdc_rx_arm();
}

void usbd_cdc_acm_bulk_out(uint8_t ep, uint32_t nbytes)
{
    cdc_acm_rx_buf_t *rx_buf = &client_rx_buf;
    if (nbytes && rx_buf->buf && rx_buf->size)
    {
        const uint8_t *buf = read_buffer;
#if defined(ENABLE_FEAT_F4HWN_OVERLAY_APPS) || defined(ENABLE_KISSTNC)
        cdc_acm_rx_total += nbytes;
#endif
        uint8_t *const ring = rx_buf->buf;
        const uint32_t ring_size = rx_buf->size;
        uint32_t pointer = *rx_buf->write_pointer;
        while (nbytes)
        {
            const uint32_t rem = ring_size - pointer;
            if (0 == rem)
            {
                pointer = 0;
                continue;
            }

            uint32_t size = rem < nbytes ? rem : nbytes;
            memcpy(ring + pointer, buf, size);
            buf += size;
            nbytes -= size;
            pointer += size;
        }

        *rx_buf->write_pointer = pointer;
    }

    /* setup next out ep read transfer, unless the ring needs the host to wait */
    cdc_rx_arm();
}

void usbd_cdc_acm_bulk_in(uint8_t ep, uint32_t nbytes)
{
    if ((nbytes % CDC_MAX_MPS) == 0 && nbytes) {
        /* send zlp */
        usbd_ep_start_write(CDC_IN_EP, NULL, 0);
    } else {
        ep_tx_busy_flag = false;
    }
}

/*!< endpoint call back */
struct usbd_endpoint cdc_out_ep = {
    .ep_addr = CDC_OUT_EP,
    .ep_cb = usbd_cdc_acm_bulk_out
};

struct usbd_endpoint cdc_in_ep = {
    .ep_addr = CDC_IN_EP,
    .ep_cb = usbd_cdc_acm_bulk_in
};

struct usbd_interface intf0;
struct usbd_interface intf1;

void cdc_acm_init(cdc_acm_rx_buf_t rx_buf)
{
    client_rx_buf.buf = rx_buf.buf;
    client_rx_buf.size = rx_buf.size;
    client_rx_buf.write_pointer = rx_buf.write_pointer;
    client_rx_buf.read_pointer = rx_buf.read_pointer;
    cdc_rx_armed = false;
    *client_rx_buf.write_pointer = 0;

    usbd_desc_register(cdc_descriptor);
    usbd_add_interface(usbd_cdc_acm_init_intf(&intf0));
    usbd_add_interface(usbd_cdc_acm_init_intf(&intf1));
    usbd_add_endpoint(&cdc_out_ep);
    usbd_add_endpoint(&cdc_in_ep);
    usbd_initialize();
}

/* Change the RX ring without touching a pending OUT transfer. The caller
 * masks the USB IRQ, resets the write pointer and then re-enables it. The
 * endpoint's own 128-byte staging buffer is unchanged, so an in-flight USB
 * packet is copied into whichever ring is active when its callback runs. */
void cdc_acm_set_rx_buffer(uint8_t *buf, uint32_t size)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    client_rx_buf.buf = buf;
    client_rx_buf.size = size;
    __COMPILER_BARRIER();
    __set_PRIMASK(primask);
}

uint8_t *cdc_acm_get_rx_buffer(void)
{
    return client_rx_buf.buf;
}

uint32_t cdc_acm_get_rx_buffer_size(void)
{
    return client_rx_buf.size;
}

/* Configure OUT-endpoint backpressure on the RX ring. With a read pointer the
 * ISR stops re-arming the endpoint when the ring lacks room for one staging
 * packet; the consumer advances *read_pointer and calls cdc_acm_rx_resume().
 * NULL restores always-rearm behavior and immediately resumes a paused
 * endpoint. Caller-provided ring reset/pointer changes may hold the USB IRQ
 * masked; nested masking is preserved. */
void cdc_acm_set_rx_flow_control(volatile uint16_t *read_pointer)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    client_rx_buf.read_pointer = read_pointer;
    if (!cdc_rx_armed)
        cdc_rx_arm();
    __COMPILER_BARRIER();
    __set_PRIMASK(primask);
}

/* Resume a paused OUT endpoint once the ring has room. Idempotent. */
void cdc_acm_rx_resume(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (!cdc_rx_armed)
        cdc_rx_arm();
    __COMPILER_BARRIER();
    __set_PRIMASK(primask);
}

volatile uint8_t dtr_enable = 0;

void usbd_cdc_acm_set_dtr(uint8_t intf, bool dtr)
{
    if (dtr) {
        dtr_enable = 1;
    } else {
        dtr_enable = 0;
    }
}

void cdc_acm_data_send_with_dtr(const uint8_t *buf, uint32_t size)
{
    if (dtr_enable && 0 != size)
    {
        ep_tx_busy_flag = true;
        usbd_ep_start_write(CDC_IN_EP, buf, size);
        uint32_t timeout = 100000;
        while (ep_tx_busy_flag && --timeout)
            ;
        if (!timeout) {
            ep_tx_busy_flag = false;
            dtr_enable = 0;  // Consider USB disconnected
        }
    }
}

void cdc_acm_data_send_with_dtr_async(const uint8_t *buf, uint32_t size)
{
    if (0 != size)
    {
        usbd_ep_start_write(CDC_IN_EP, buf, size);
    }
}

#if defined(ENABLE_FEAT_F4HWN_OVERLAY_APPS) || defined(ENABLE_KISSTNC)
/* Overlay apps: start a send the caller waits for (ep_tx_busy_flag clears when
 * the host has taken it).  Whatever a timed-out send left in the FIFO is
 * cancelled first.  Unlike cdc_acm_data_send_with_dtr, a host that is slow to
 * read never clears dtr_enable: the caller gives up with cdc_acm_cancel_send. */
void cdc_acm_cancel_send(void)
{
    /* A few cycles: the endpoint index is shared with the ISR.  PRIMASK is
     * restored, not cleared: a caller that masked interrupts keeps them so. */
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    usbd_ep_cancel_write(CDC_IN_EP);
    ep_tx_busy_flag = false;
    __set_PRIMASK(primask);
}

bool cdc_acm_start_send(const uint8_t *buf, uint32_t size)
{
    cdc_acm_cancel_send();
    ep_tx_busy_flag = true;
    if (usbd_ep_start_write(CDC_IN_EP, buf, size) == 0)
        return true;
    ep_tx_busy_flag = false;
    return false;
}
#endif
