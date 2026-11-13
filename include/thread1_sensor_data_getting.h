#ifndef PREDICTIVE_ANALYSIS_THREAD1_SENSOR_DATA_GETTING_H
#define PREDICTIVE_ANALYSIS_THREAD1_SENSOR_DATA_GETTING_H

#include <zephyr/kernel.h>

#include "app.h"

/* Bounded static handoff; the sensor producer never waits for the consumer. */
extern struct k_msgq imu_samples;

/* Start the watchdog and sensor producer; returns 0 or a negative errno. */
int sensor_data_thread_start(void);

#endif
