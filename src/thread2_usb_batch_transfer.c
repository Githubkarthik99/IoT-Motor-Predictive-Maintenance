#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "thread1_sensor_data_getting.h"
#include "thread2_usb_batch_transfer.h"
#include "usb.h"

LOG_MODULE_REGISTER(usb_batch_transfer_thread, LOG_LEVEL_INF);

#define USB_BATCH_TRANSFER_THREAD_PRIORITY 6
#define USB_BATCH_TRANSFER_THREAD_STACK_SIZE 4096

/* Wait for complete sensor batches; this is where model processing will go. */
static void thread2_usb_batch_transfer(void *, void *, void *)
{
	bool connected;
	int ret;

	while (true) {
		/* Wait until thread 1 has finished filling the shared batch. */
		k_sem_take(&imu_batch_ready, K_FOREVER);

		ret = usb_is_connected(&connected);
		if (ret < 0) {
			LOG_ERR("Failed to check USB connection (%d)", ret);
		} else if (connected) {
			ret = usb_write((const uint8_t *)&imu_data_batch,
					sizeof(imu_data_batch));
			if (ret < 0) {
				LOG_WRN("USB transmit queue full; dropping batch (%d)", ret);
			}
		}

		/* usb_write copies the frame to its own queue before returning. */
		k_sem_give(&imu_batch_consumed);
	}
}

/* Created suspended; main starts it after module initialization. */
K_THREAD_DEFINE(usb_batch_transfer_thread_tid,
		USB_BATCH_TRANSFER_THREAD_STACK_SIZE,
		thread2_usb_batch_transfer, NULL, NULL, NULL,
		USB_BATCH_TRANSFER_THREAD_PRIORITY, 0, SYS_FOREVER_MS);

void usb_batch_transfer_thread_start(void)
{
	k_thread_start(usb_batch_transfer_thread_tid);
}
