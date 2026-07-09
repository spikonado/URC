#include "encoder.h"
#include "motor.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

int main(void)
{
	int ret;
	int32_t counts[ENCODER_COUNT];

	ret = motor_init();
	if (ret) {
		printk("motor_init failed: %d\n", ret);
		return 0;
	}

	ret = encoder_init();
	if (ret) {
		printk("encoder_init failed: %d\n", ret);
		return 0;
	}

	ret = drivers_wake();
	if (ret) {
		printk("drivers_wake failed: %d\n", ret);
		return 0;
	}

	printk("URC motor firmware ready\n");

	while (1) {
		for (uint8_t i = 0; i < ENCODER_COUNT; i++) {
			ret = encoder_get_count(i, &counts[i]);
			if (ret) {
				printk("encoder_get_count(%u) failed: %d\n", i, ret);
				return 0;
			}
		}

		printk("enc: %ld %ld %ld %ld\n",
		       (long)counts[0],
		       (long)counts[1],
		       (long)counts[2],
		       (long)counts[3]);
		k_msleep(500);
	}

	return 0;
}
