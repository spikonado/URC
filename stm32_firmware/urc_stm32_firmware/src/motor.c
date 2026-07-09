#include "motor.h"

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

/* DRV8256P tWAKE after nSLEEP rising edge before inputs are accepted. */
#define DRV8256_WAKE_DELAY_MS 1

#define MOTOR_NODE(n) DT_NODELABEL(motor##n)

struct motor_hw {
	const struct pwm_dt_spec in1;
	const struct pwm_dt_spec in2;
};

static const struct motor_hw motors[MOTOR_COUNT] = {
	{
		.in1 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(1), 0),
		.in2 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(1), 1),
	},
	{
		.in1 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(2), 0),
		.in2 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(2), 1),
	},
	{
		.in1 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(3), 0),
		.in2 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(3), 1),
	},
	{
		.in1 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(4), 0),
		.in2 = PWM_DT_SPEC_GET_BY_IDX(MOTOR_NODE(4), 1),
	},
};

static const struct gpio_dt_spec nsleep =
	GPIO_DT_SPEC_GET(DT_NODELABEL(nsleep), gpios);

static int motor_apply(uint8_t id, uint32_t pulse1, uint32_t pulse2)
{
	const struct motor_hw *m = &motors[id];
	int ret;

	ret = pwm_set_pulse_dt(&m->in1, pulse1);
	if (ret) {
		return ret;
	}

	return pwm_set_pulse_dt(&m->in2, pulse2);
}

int motor_init(void)
{
	int ret;

	if (!gpio_is_ready_dt(&nsleep)) {
		return -ENODEV;
	}

	ret = gpio_pin_configure_dt(&nsleep, GPIO_OUTPUT_INACTIVE);
	if (ret) {
		return ret;
	}

	for (uint8_t i = 0; i < MOTOR_COUNT; i++) {
		if (!pwm_is_ready_dt(&motors[i].in1) ||
		    !pwm_is_ready_dt(&motors[i].in2)) {
			return -ENODEV;
		}

		ret = motor_coast(i);
		if (ret) {
			return ret;
		}
	}

	return 0;
}

int motor_set(uint8_t id, int32_t duty_permille)
{
	uint32_t period;
	uint32_t pulse;

	if (id >= MOTOR_COUNT) {
		return -EINVAL;
	}

	duty_permille = CLAMP(duty_permille, -1000, 1000);
	period = motors[id].in1.period;
	pulse = (uint32_t)((int64_t)period *
			   (duty_permille < 0 ? -duty_permille : duty_permille) /
			   1000);

	if (duty_permille > 0) {
		/* Forward: PWM on IN1, IN2 low */
		return motor_apply(id, pulse, 0);
	}

	if (duty_permille < 0) {
		/* Reverse: IN1 low, PWM on IN2 */
		return motor_apply(id, 0, pulse);
	}

	return motor_coast(id);
}

int motor_brake(uint8_t id)
{
	if (id >= MOTOR_COUNT) {
		return -EINVAL;
	}

	/* Both inputs high = short brake on DRV8256P */
	return motor_apply(id, motors[id].in1.period, motors[id].in2.period);
}

int motor_coast(uint8_t id)
{
	if (id >= MOTOR_COUNT) {
		return -EINVAL;
	}

	return motor_apply(id, 0, 0);
}

int drivers_wake(void)
{
	int ret = gpio_pin_set_dt(&nsleep, 1);

	if (ret) {
		return ret;
	}

	k_msleep(DRV8256_WAKE_DELAY_MS);
	return 0;
}

int drivers_sleep(void)
{
	return gpio_pin_set_dt(&nsleep, 0);
}
