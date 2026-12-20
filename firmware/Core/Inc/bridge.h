#ifndef HIDBRIDGE_BRIDGE_H
#define HIDBRIDGE_BRIDGE_H

#include <stdint.h>

/* USB callbacks run in interrupt context. */
void Bridge_Reset(void);
void Bridge_SetDtr(uint8_t enabled);
void Bridge_Receive(uint8_t *data, uint32_t length);
void Bridge_Poll(void);

#endif
