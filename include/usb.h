#ifndef PREDICTIVE_ANALYSIS_USB_H
#define PREDICTIVE_ANALYSIS_USB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Set up interrupt-driven CDC-ACM transmit; returns 0 or a negative errno. */
int usb_init(void);

/* Read host DTR state; returns 0 or a negative errno. */
int usb_is_connected(bool *connected);

/* Queue bytes for interrupt-driven CDC-ACM transmit without waiting for USB. */
int usb_write(const uint8_t *data, size_t length);

#endif
