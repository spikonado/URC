#ifndef URC_ENCODER_H_
#define URC_ENCODER_H_

#include <stdint.h>

#define ENCODER_COUNT 4

/**
 * Configure encoder GPIO inputs and both-edge EXTI callbacks for 4x
 * software quadrature decoding.
 *
 * @return 0 on success, negative errno on failure
 */
int encoder_init(void);

/**
 * Atomically read the current quadrature count for an encoder.
 *
 * @param id Encoder / motor index 0..3
 * @param count Output for the current count
 * @return 0 on success, -EINVAL if id is out of range or count is NULL
 */
int encoder_get_count(uint8_t id, int32_t *count);

/**
 * Atomically reset an encoder count to zero.
 *
 * @param id Encoder / motor index 0..3
 * @return 0 on success, -EINVAL if id is out of range
 */
int encoder_reset(uint8_t id);

/**
 * Atomically set an encoder count to an absolute value.
 *
 * @param id Encoder / motor index 0..3
 * @param value New count value
 * @return 0 on success, -EINVAL if id is out of range
 */
int encoder_set(uint8_t id, int32_t value);

#endif /* URC_ENCODER_H_ */
