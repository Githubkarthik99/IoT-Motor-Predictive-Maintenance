#ifndef EI_INFERENCE_H
#define EI_INFERENCE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EI_INFERENCE_SAMPLE_COUNT 400U
#define EI_INFERENCE_AXIS_COUNT 3U
#define EI_INFERENCE_SAMPLE_RATE_HZ 400U
#define EI_INFERENCE_VALUE_COUNT \
	(EI_INFERENCE_SAMPLE_COUNT * EI_INFERENCE_AXIS_COUNT)

enum ei_motor_state {
	EI_MOTOR_STATE_OFF = 0,
	EI_MOTOR_STATE_NORMAL = 1,
	EI_MOTOR_STATE_MISALIGNED = 2,
	EI_MOTOR_STATE_ANOMALY = 3,
};

struct ei_inference_result {
	uint8_t state;
	uint8_t confidence_x100;
	uint16_t score_x100;
	float anomaly_score;
};

int ei_inference_init(void);
int ei_inference_process_window(const float *interleaved_xyz,
			       size_t value_count,
			       struct ei_inference_result *result);

#ifdef __cplusplus
}
#endif

#endif
