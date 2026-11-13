#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "ei_inference.h"
#include "imu.h"

LOG_MODULE_REGISTER(imu, LOG_LEVEL_INF);

static const struct device *imu_sensor = DEVICE_DT_GET(DT_NODELABEL(lsm6ds3tr_c));
K_TIMER_DEFINE(imu_sample_timer, NULL, NULL);

int imu_init(void)
{
    /* LSM6DS3TR-C hardware ODR steps to 416 Hz (closest hardware rate >= 400 Hz) */
    struct sensor_value odr = { .val1 = IMU_SAMPLE_RATE_HZ, .val2 = 0 };

    if (!device_is_ready(imu_sensor)) {
        return -ENODEV;
    }

    int ret = sensor_attr_set(imu_sensor, SENSOR_CHAN_ACCEL_XYZ,
                              SENSOR_ATTR_SAMPLING_FREQUENCY, &odr);
    if (ret < 0) {
        return ret;
    }

    /* Poll registers at exact model rate: 400 Hz (2500 us period) */
    k_timer_start(&imu_sample_timer,
                  K_USEC(1000000U / EI_INFERENCE_SAMPLE_RATE_HZ),
                  K_USEC(1000000U / EI_INFERENCE_SAMPLE_RATE_HZ));
    return 0;
}

int imu_read_acceleration(struct imu_sample *sample)
{
    struct sensor_value accel[3];
    int ret = sensor_sample_fetch(imu_sensor);
    if (ret < 0) {
        return ret;
    }
    ret = sensor_channel_get(imu_sensor, SENSOR_CHAN_ACCEL_XYZ, accel);
    if (ret < 0) {
        return ret;
    }
    sample->x = (float)sensor_value_to_double(&accel[0]);
    sample->y = (float)sensor_value_to_double(&accel[1]);
    sample->z = (float)sensor_value_to_double(&accel[2]);
    return 0;
}

void imu_wait_for_data_ready(void)
{
    k_timer_status_sync(&imu_sample_timer);
}