/* Resident KISS TNC app: workspace supplied by the firmware. */
#ifndef KISSTNC_APP_H
#define KISSTNC_APP_H

#include <stdint.h>

/* The resident TNC borrows the external-flash sector cache and hands it to
 * the app for the three slicer frame buffers. Resident firmware must not
 * write external flash while this buffer is in use. */
void tnc_set_work_buffer(uint8_t *buf, uint32_t size);

#endif /* KISSTNC_APP_H */
