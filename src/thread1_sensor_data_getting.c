#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include "app.h"
#include "imu.h"
#include "thread1_sensor_data_getting.h"

LOG_MODULE_REGISTER(sensor_data_thread, LOG_LEVEL_INF);

#define WATCHDOG_TIMEOUT_MS 10000
K_MSGQ_DEFINE(imu_samples, sizeof(struct imu_sample), 256, 4);

static const struct device *watchdog = DEVICE_DT_GET(DT_NODELABEL(wdt0));
static int watchdog_channel = -1;

static int watchdog_start(void)
{
    const struct wdt_timeout_cfg cfg = {
        .window.max = WATCHDOG_TIMEOUT_MS,
        .flags = WDT_FLAG_RESET_SOC,
    };
    if (!device_is_ready(watchdog)) {
        return -ENODEV;
    }
    watchdog_channel = wdt_install_timeout(watchdog, &cfg);
    if (watchdog_channel < 0) {
        return watchdog_channel;
    }
    return wdt_setup(watchdog, 0);
}

static void sensor_data_getting_thread(void *p1, void *p2, void *p3)
{
    struct imu_sample sample = {0};
    uint32_t seq = 0;
    ARG_UNUSED(p1); ARG_UNUSED(p2); ARG_UNUSED(p3);

    while (true) {
        imu_wait_for_data_ready();
        wdt_feed(watchdog, watchdog_channel);

        if (imu_read_acceleration(&sample) == 0) {
            sample.sequence = seq++;
            if (k_msgq_put(&imu_samples, &sample, K_NO_WAIT) < 0) {
                /* Drop oldest sample if full so queue stays fresh */
                struct imu_sample dummy;
                k_msgq_get(&imu_samples, &dummy, K_NO_WAIT);
                k_msgq_put(&imu_samples, &sample, K_NO_WAIT);
            }
        }
    }
}

K_THREAD_DEFINE(sensor_data_thread_tid, 2048,
                sensor_data_getting_thread, NULL, NULL, NULL,
                5, K_FP_REGS, SYS_FOREVER_MS);

int sensor_data_thread_start(void)
{
    int ret = watchdog_start();
    if (ret < 0) {
        return ret;
    }
    k_thread_start(sensor_data_thread_tid);
    return 0;
}