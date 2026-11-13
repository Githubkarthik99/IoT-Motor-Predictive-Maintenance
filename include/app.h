#ifndef PREDICTIVE_ANALYSIS_APP_H
#define PREDICTIVE_ANALYSIS_APP_H

#include <stdint.h>

#define IMU_SAMPLE_RATE_HZ 416U

/* One XYZ accelerometer reading in m/s^2. */
struct imu_sample {
	float x;
	float y;
	float z;
	uint32_t sequence;
};

#endif
