#include "encoder.h"

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#define ENCODER_NODE(n) DT_NODELABEL(motor##n)

/*
 * 4x quadrature decode: index = (prev_ab << 2) | curr_ab.
 * +1 = forward, -1 = reverse, 0 = no change / illegal transition.
 */
static const int8_t quad_table[16] = {
	0,  +1, -1,  0,
	-1,  0,  0, +1,
	+1,  0,  0, -1,
	 0, -1, +1,  0,
};

struct encoder_hw {
	struct gpio_dt_spec a;
	struct gpio_dt_spec b;
	struct gpio_callback cb_a;
	struct gpio_callback cb_b;
	atomic_t count;
	uint8_t prev;
};

static struct encoder_hw encoders[ENCODER_COUNT] = {
	{
		.a = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(1), enc_gpios, 0),
		.b = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(1), enc_gpios, 1),
	},
	{
		.a = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(2), enc_gpios, 0),
		.b = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(2), enc_gpios, 1),
	},
	{
		.a = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(3), enc_gpios, 0),
		.b = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(3), enc_gpios, 1),
	},
	{
		.a = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(4), enc_gpios, 0),
		.b = GPIO_DT_SPEC_GET_BY_IDX(ENCODER_NODE(4), enc_gpios, 1),
	},
};

static void encoder_channel_isr(const struct device *port,
				struct gpio_callback *cb, uint32_t pins)
{
	struct encoder_hw *enc = NULL;

	ARG_UNUSED(port);
	ARG_UNUSED(pins);

	for (uint8_t i = 0; i < ENCODER_COUNT; i++) {
		if (cb == &encoders[i].cb_a || cb == &encoders[i].cb_b) {
			enc = &encoders[i];
			break;
		}
	}

	if (enc == NULL) {
		return;
	}

	int a_val = gpio_pin_get_dt(&enc->a);
	int b_val = gpio_pin_get_dt(&enc->b);

	if (a_val < 0 || b_val < 0) {
		return;
	}

	uint8_t curr = ((a_val > 0) << 1) | (b_val > 0);
	int8_t delta = quad_table[(enc->prev << 2) | curr];

	enc->prev = curr;
	if (delta != 0) {
		atomic_add(&enc->count, delta);
	}
}

static int encoder_configure_pin(struct gpio_dt_spec *pin)
{
	if (!gpio_is_ready_dt(pin)) {
		return -ENODEV;
	}

	return gpio_pin_configure_dt(pin, GPIO_INPUT);
}

static int encoder_enable_irq(struct gpio_dt_spec *pin, struct gpio_callback *cb)
{
	int ret;

	ret = gpio_pin_interrupt_configure_dt(pin, GPIO_INT_EDGE_BOTH);
	if (ret) {
		return ret;
	}

	gpio_init_callback(cb, encoder_channel_isr, BIT(pin->pin));
	return gpio_add_callback(pin->port, cb);
}

int encoder_init(void)
{
	int ret;

	for (uint8_t i = 0; i < ENCODER_COUNT; i++) {
		struct encoder_hw *enc = &encoders[i];
		int a_val;
		int b_val;

		ret = encoder_configure_pin(&enc->a);
		if (ret) {
			return ret;
		}

		ret = encoder_configure_pin(&enc->b);
		if (ret) {
			return ret;
		}

		a_val = gpio_pin_get_dt(&enc->a);
		b_val = gpio_pin_get_dt(&enc->b);
		if (a_val < 0 || b_val < 0) {
			return -EIO;
		}

		enc->prev = ((a_val > 0) << 1) | (b_val > 0);
		atomic_set(&enc->count, 0);

		ret = encoder_enable_irq(&enc->a, &enc->cb_a);
		if (ret) {
			return ret;
		}

		ret = encoder_enable_irq(&enc->b, &enc->cb_b);
		if (ret) {
			return ret;
		}
	}

	return 0;
}

int encoder_get_count(uint8_t id, int32_t *count)
{
	if (id >= ENCODER_COUNT || count == NULL) {
		return -EINVAL;
	}

	*count = (int32_t)atomic_get(&encoders[id].count);
	return 0;
}

int encoder_reset(uint8_t id)
{
	return encoder_set(id, 0);
}

int encoder_set(uint8_t id, int32_t value)
{
	if (id >= ENCODER_COUNT) {
		return -EINVAL;
	}

	atomic_set(&encoders[id].count, value);
	return 0;
}
