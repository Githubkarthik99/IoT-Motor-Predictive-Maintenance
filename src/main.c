#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ble.h"
#include "imu.h"
#include "thread1_sensor_data_getting.h"
#include "thread2_dsp_consumer.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

/* Initialize the sensor and workers, then leave work to their threads. */
void main(void)
{
	int ret;

	LOG_INF("Starting predictive analysis sample");

	ret = ble_telemetry_init();
	if (ret < 0) {
		LOG_ERR("BLE telemetry initialization failed (%d)", ret);
		return;
	}

	ret = imu_init();
	if (ret < 0) {
		LOG_ERR("IMU initialization failed (%d)", ret);
		return;
	}

	ret = dsp_consumer_thread_start();
	if (ret < 0) {
		LOG_ERR("DSP consumer startup failed (%d)", ret);
		return;
	}

	ret = sensor_data_thread_start();
	if (ret < 0) {
		LOG_ERR("Sensor thread/watchdog startup failed (%d)", ret);
		return;
	}

	LOG_INF("Initialization complete; main thread sleeping");
	k_sleep(K_FOREVER);
}
