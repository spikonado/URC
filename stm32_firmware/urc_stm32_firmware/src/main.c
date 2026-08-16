#include "bridge.h"
#include "encoder.h"
#include "motor.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

int main(void)
{
	int ret;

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

	/* Drivers awake by default; the watchdog holds motors coasted until the
	 * first valid frame arrives. SET_ENABLE(0) is the explicit sleep path.
	 */
	ret = drivers_wake();
	if (ret) {
		printk("drivers_wake failed: %d\n", ret);
		return 0;
	}

	ret = bridge_init();
	if (ret) {
		printk("bridge_init failed: %d\n", ret);
		return 0;
	}

	printk("URC motor firmware ready (SPI bridge to ESP32 up)\n");
	return 0;
}
