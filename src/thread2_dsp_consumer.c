#include <stdbool.h>
#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ble.h"
#include "ei_inference.h"
#include "thread1_sensor_data_getting.h"
#include "thread2_dsp_consumer.h"

LOG_MODULE_REGISTER(dsp_consumer, LOG_LEVEL_INF);

static float model_window[EI_INFERENCE_VALUE_COUNT];
static size_t sample_idx;
static bool have_prev_seq;
static uint32_t prev_seq;
static uint8_t telemetry_sequence;

static void dsp_consumer_thread(void *p1, void *p2, void *p3)
{
	struct imu_sample sample;
	struct ei_inference_result inference = {0};
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	while (true) {
		if (k_msgq_get(&imu_samples, &sample, K_FOREVER) < 0) {
			continue;
		}

		if (have_prev_seq && sample.sequence != prev_seq + 1U) {
			sample_idx = 0U;
		}
		prev_seq = sample.sequence;
		have_prev_seq = true;

		const size_t base = sample_idx * EI_INFERENCE_AXIS_COUNT;
		model_window[base] = sample.x;
		model_window[base + 1U] = sample.y;
		model_window[base + 2U] = sample.z;

		if (++sample_idx < EI_INFERENCE_SAMPLE_COUNT) {
			continue;
		}
		sample_idx = 0U;

		k_yield();
		const int inference_ret = ei_inference_process_window(
			model_window, EI_INFERENCE_VALUE_COUNT, &inference);
		if (inference_ret < 0) {
			LOG_ERR("Edge Impulse inference failed (%d)", inference_ret);
			continue;
		}

		const struct motor_telemetry_payload telemetry = {
			.fault_state = inference.state,
			.anomaly_score_x100 = inference.score_x100,
			.dominant_freq_hz = 0U,
			.rms_vibration_mg = 0U,
			.sequence_id = telemetry_sequence++,
		};
		const int queue_ret = ble_send_telemetry(&telemetry);
		if (queue_ret < 0) {
			LOG_WRN("Failed to queue inference telemetry (%d)", queue_ret);
		}
	}
}

K_THREAD_DEFINE(dsp_consumer_thread_tid, 8192,
		dsp_consumer_thread, NULL, NULL, NULL,
		10, K_FP_REGS, SYS_FOREVER_MS);

int dsp_consumer_thread_start(void)
{
	const int ret = ei_inference_init();
	if (ret < 0) {
		return ret;
	}

	sample_idx = 0U;
	have_prev_seq = false;
	telemetry_sequence = 0U;
	k_thread_start(dsp_consumer_thread_tid);
	return 0;
}
