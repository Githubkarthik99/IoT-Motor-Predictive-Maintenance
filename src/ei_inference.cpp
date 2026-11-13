#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "ei_inference.h"
#include "edge-impulse-sdk/porting/ei_classifier_porting.h"
#include "edge-impulse-sdk/classifier/ei_model_types.h"
#include "edge-impulse-sdk/classifier/ei_run_dsp.h"
#include "edge-impulse-sdk/classifier/inferencing_engines/anomaly.h"
#include "edge-impulse-sdk/classifier/inferencing_engines/tflite_eon.h"
#include "model-parameters/model_variables.h"

LOG_MODULE_REGISTER(ei_inference, LOG_LEVEL_INF);

namespace {

constexpr size_t kEiPoolSize = 32U * 1024U;
constexpr size_t kFeatureCount = EI_CLASSIFIER_NN_INPUT_FRAME_SIZE;
constexpr size_t kLabelCount = EI_CLASSIFIER_LABEL_COUNT;

alignas(16) uint8_t ei_pool[kEiPoolSize];
size_t ei_pool_offset = 0U;
size_t ei_pool_persistent_end = 0U;

float feature_values[kFeatureCount];
const float *active_signal = nullptr;
TfLiteTensor input_tensor;
TfLiteTensor output_tensor;
bool initialized = false;

/* Strictly 16-byte aligned static bump allocator */
void *pool_allocate(size_t size)
{
    if (size == 0U) {
        size = 1U;
    }
    const size_t aligned_offset = (ei_pool_offset + 15U) & ~static_cast<size_t>(15U);
    if (aligned_offset + size > sizeof(ei_pool)) {
        return nullptr;
    }
    void *ptr = &ei_pool[aligned_offset];
    ei_pool_offset = aligned_offset + size;
    return ptr;
}

int read_signal(size_t offset, size_t length, float *output)
{
    if (!active_signal || !output || offset + length > EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
        return ei::EIDSP_PARAMETER_INVALID;
    }
    memcpy(output, active_signal + offset, length * sizeof(float));
    return ei::EIDSP_OK;
}

uint16_t score_to_u16(float value)
{
    if (!isfinite(value) || value <= 0.0f) return 0U;
    if (value >= 65535.0f) return UINT16_MAX;
    return static_cast<uint16_t>(value + 0.5f);
}

uint8_t class_state(const char *label)
{
    if (strcmp(label, "off") == 0) return EI_MOTOR_STATE_OFF;
    if (strcmp(label, "normal") == 0) return EI_MOTOR_STATE_NORMAL;
    if (strcmp(label, "misaligned") == 0) return EI_MOTOR_STATE_MISALIGNED;
    return EI_MOTOR_STATE_NORMAL;
}

} // namespace

/* C++ linkage to match ei_classifier_porting.h and ei_run_dsp.h */
void *ei_malloc(size_t size)
{
    return pool_allocate(size);
}

void *ei_calloc(size_t nitems, size_t size)
{
    const size_t bytes = nitems * size;
    void *ptr = pool_allocate(bytes);
    if (ptr != nullptr) {
        memset(ptr, 0, bytes);
    }
    return ptr;
}

void ei_free(void *ptr)
{
    ARG_UNUSED(ptr);
}

void ei_printf(const char *format, ...)
{
    ARG_UNUSED(format);
}

void ei_printf_float(float value)
{
    ARG_UNUSED(value);
}

extern "C" int ei_inference_init(void)
{
    if (initialized) {
        return 0;
    }

    auto *graph_config = static_cast<ei_config_tflite_eon_graph_t *>(
        ei_learning_block_config_1159765_4.graph_config);

    if (!graph_config || !graph_config->model_init ||
        graph_config->model_init(ei_aligned_calloc) != kTfLiteOk) {
        LOG_ERR("EON model_init failed");
        return -ENOMEM;
    }

    if (graph_config->model_input(0, &input_tensor) != kTfLiteOk ||
        graph_config->model_output(0, &output_tensor) != kTfLiteOk) {
        LOG_ERR("EON tensor binding failed");
        return -EINVAL;
    }

    ei_pool_persistent_end = ei_pool_offset;
    initialized = true;
    LOG_INF("EON model initialized (%u bytes persistent)", (unsigned int)ei_pool_persistent_end);
    return 0;
}

extern "C" int ei_inference_process_window(
    const float *interleaved_xyz,
    size_t value_count,
    struct ei_inference_result *result)
{
    if (!initialized || !interleaved_xyz || !result ||
        value_count != EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
        return -EINVAL;
    }

    /* Reclaim temporary DSP scratch space while keeping persistent model tensors intact */
    ei_pool_offset = ei_pool_persistent_end;
    active_signal = interleaved_xyz;

    ei::signal_t signal = {};
    signal.get_data = read_signal;
    signal.total_length = value_count;

    ei::matrix_t feature_matrix(1U, kFeatureCount, feature_values);
    ei_feature_t feature_view = {};
    feature_view.matrix = &feature_matrix;
    feature_view.blockId = ei_dsp_blocks_1159765_1[0].blockId;

    const int dsp_ret = ei_dsp_blocks_1159765_1[0].extract_fn(
        &signal, &feature_matrix, ei_dsp_blocks_1159765_1[0].config,
        static_cast<float>(EI_CLASSIFIER_FREQUENCY));
    active_signal = nullptr;

    if (dsp_ret != ei::EIDSP_OK) {
        return -EIO;
    }

    ei_impulse_result_t ei_result = {};
    uint32_t block_inputs[] = {2U};
    auto anomaly_config = ei_learning_block_config_1159765_3;

    if (run_kmeans_anomaly(&impulse_1159765_1, &feature_view, 0U, block_inputs, 1U,
                           &ei_result, &anomaly_config, false) != EI_IMPULSE_OK) {
        return -EIO;
    }

    ei_feature_t raw_outputs[1] = {};
    if (fill_input_tensor_from_matrix(&feature_view, raw_outputs, &input_tensor,
                                      block_inputs, 1U, 1U, kLabelCount) != EI_IMPULSE_OK) {
        return -EIO;
    }

    auto *graph_config = static_cast<ei_config_tflite_eon_graph_t *>(
        ei_learning_block_config_1159765_4.graph_config);

    if (graph_config->model_invoke() != kTfLiteOk) {
        return -EIO;
    }

    float best_prob = -1.0f;
    uint8_t winner_state = EI_MOTOR_STATE_NORMAL;

    for (size_t ix = 0; ix < kLabelCount; ++ix) {
        const float prob = static_cast<float>(
            output_tensor.data.int8[ix] - output_tensor.params.zero_point) *
            output_tensor.params.scale;
        if (prob > best_prob) {
            best_prob = prob;
            winner_state = class_state(ei_classifier_inferencing_categories_1159765_1[ix]);
        }
    }

    const uint16_t conf_x100 = score_to_u16(best_prob * 100.0f);
    result->confidence_x100 = static_cast<uint8_t>(conf_x100 > 100U ? 100U : conf_x100);
    result->anomaly_score = ei_result.anomaly;

    if (result->anomaly_score > 1.0f) {
        result->state = EI_MOTOR_STATE_ANOMALY;
        result->score_x100 = score_to_u16(result->anomaly_score * 100.0f);
    } else {
        result->state = winner_state;
        result->score_x100 = result->confidence_x100;
    }

    return 0;
}