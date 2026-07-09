#ifndef URC_MOTOR_H_
#define URC_MOTOR_H_

#include <stdint.h>

#define MOTOR_COUNT 4

/**
 * Initialize PWM outputs for all four motors and the shared nSLEEP GPIO.
 * Motors start coasted (both inputs low). Drivers remain asleep until
 * drivers_wake() is called.
 *
 * @return 0 on success, negative errno on failure
 */
int motor_init(void);

/**
 * Set motor duty cycle using sign-magnitude drive on the DRV8256P.
 *
 * @param id Motor index 0..3
 * @param duty_permille Signed duty in [-1000, 1000]; positive drives IN1,
 *                      negative drives IN2, zero coasts
 * @return 0 on success, negative errno on failure
 */
int motor_set(uint8_t id, int32_t duty_permille);

/**
 * Short-brake a motor (both inputs high).
 *
 * @param id Motor index 0..3
 * @return 0 on success, negative errno on failure
 */
int motor_brake(uint8_t id);

/**
 * Coast a motor (both inputs low).
 *
 * @param id Motor index 0..3
 * @return 0 on success, negative errno on failure
 */
int motor_coast(uint8_t id);

/**
 * Drive shared nSLEEP high and wait for the DRV8256P wake time (~1 ms).
 *
 * @return 0 on success, negative errno on failure
 */
int drivers_wake(void);

/**
 * Drive shared nSLEEP low so all four DRV8256P drivers sleep.
 *
 * @return 0 on success, negative errno on failure
 */
int drivers_sleep(void);

#endif /* URC_MOTOR_H_ */
