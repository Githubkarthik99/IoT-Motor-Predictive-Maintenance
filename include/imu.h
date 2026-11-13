#ifndef PREDICTIVE_ANALYSIS_IMU_H
#define PREDICTIVE_ANALYSIS_IMU_H

#include "app.h"

/* Configure the IMU; returns 0 or a negative errno. */
int imu_init(void);

/* Read XYZ acceleration in m/s^2; returns 0 or a negative errno. */
int imu_read_acceleration(struct imu_sample *sample);

/* Block until the IMU signals a new sample. */
void imu_wait_for_data_ready(void);

#endif
