#include <errno.h>

#include <zephyr/device.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/ring_buffer.h>

#include "usb.h"

LOG_MODULE_REGISTER(usb_transport, LOG_LEVEL_INF);

#define USB_TX_BUFFER_SIZE 8192
#define USB_TX_CHUNK_SIZE 64

static const struct device *usb_uart =DEVICE_DT_GET(DT_NODELABEL(board_cdc_acm_uart));
static uint8_t tx_storage[USB_TX_BUFFER_SIZE];
static struct ring_buf tx_ring;
static uint8_t pending_tx[USB_TX_CHUNK_SIZE];
static size_t pending_length;
static size_t pending_offset;

/* Feed queued bytes into the CDC-ACM UART whenever its TX interrupt fires. */
static void usb_uart_callback(const struct device *dev, void *)
{
	int sent;

	uart_irq_update(dev);
	if (!uart_irq_tx_ready(dev)) {
		return;
	}

	if (pending_offset == pending_length) {
		/* Refill the small staging buffer from the larger ring buffer. */
		pending_length = ring_buf_get(&tx_ring, pending_tx,
					      sizeof(pending_tx));
		pending_offset = 0;
	}

	if (pending_length == 0) {
		uart_irq_tx_disable(dev);
		return;
	}

	/* Advance only by the bytes accepted; the rest stays pending. */
	sent = uart_fifo_fill(dev, &pending_tx[pending_offset],
			      pending_length - pending_offset);
	if (sent < 0) {
		LOG_ERR("USB UART FIFO write failed (%d)", sent);
		pending_length = 0;
		pending_offset = 0;
		uart_irq_tx_disable(dev);
		return;
	}

	pending_offset += sent;
}

/* Initialize the CDC-ACM UART's non-blocking transmit path. */
int usb_init(void)
{
	if (!device_is_ready(usb_uart)) {
		LOG_ERR("USB CDC-ACM UART is not ready");
		return -ENODEV;
	}

	ring_buf_init(&tx_ring, sizeof(tx_storage), tx_storage);
	return uart_irq_callback_set(usb_uart, usb_uart_callback);
}

/* Report whether the host has opened the CDC-ACM port (DTR asserted). */
int usb_is_connected(bool *connected)
{
	uint32_t dtr = 0;
	int ret = uart_line_ctrl_get(usb_uart, UART_LINE_CTRL_DTR, &dtr);

	if (ret < 0) {
		return ret;
	}

	*connected = dtr != 0;
	return 0;
}

/* Copy a complete frame into the TX ring; the ISR sends it in the background. */
int usb_write(const uint8_t *data, size_t length)
{
	/* Refuse a partial frame so its sync header and samples stay together. */
	if (ring_buf_space_get(&tx_ring) < length) {
		return -ENOSPC;
	}

	if (ring_buf_put(&tx_ring, data, length) != length) {
		return -ENOSPC;
	}

	uart_irq_tx_enable(usb_uart);
	return 0;
}
