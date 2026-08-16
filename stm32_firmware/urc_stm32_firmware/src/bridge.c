#include "bridge.h"

#include "encoder.h"
#include "motor.h"
#include "protocol.h"

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/printk.h>

#include <string.h>

#define URC_SPI_NODE DT_NODELABEL(spi1)

/*
 * The comms watchdog only matters when the link is silent, which is exactly
 * when a peripheral-side spi_transceive() never completes (no clock from the
 * controller). So frame timing cannot come from the SPI call itself; a timer
 * drives it instead.
 */
#define WATCHDOG_TIMEOUT_MS 500

/* Full-scale duty command magnitude (int16). */
#define DUTY_FULL_SCALE 32767

static const struct device *spi_dev = DEVICE_DT_GET(URC_SPI_NODE);

/*
 * Peripheral: hardware NSS on PA4 gates reception; SPI_OP_MODE_SLAVE selects
 * peripheral mode. Frequency is the controller's choice (10 MHz), the value
 * here is ignored.
 */
static const struct spi_config spi_cfg = {
	.frequency = 1000000,
	.operation = SPI_OP_MODE_SLAVE | SPI_TRANSFER_MSB | SPI_WORD_SET(8),
};

static struct urc_cmd_frame rx_frame __attribute__((aligned(4)));
static struct urc_tlm_frame tx_frame __attribute__((aligned(4)));

static const struct spi_buf rx_buf = {
	.buf = &rx_frame,
	.len = URC_FRAME_LEN,
};
static const struct spi_buf_set rx_bufs = {
	.buffers = &rx_buf,
	.count = 1,
};
static const struct spi_buf tx_buf = {
	.buf = &tx_frame,
	.len = URC_FRAME_LEN,
};
static const struct spi_buf_set tx_bufs = {
	.buffers = &tx_buf,
	.count = 1,
};

static atomic_t status_flags;
static atomic_t last_frame_ms;
static atomic_t seq_echo;

/* Pending config response to send in the next frame; 0 = none. */
static uint8_t pending_cfg_cmd;
static uint8_t pending_cfg_result;
static uint8_t pending_cfg_payload[6];

static void apply_duties(const int16_t duty[4])
{
	for (uint8_t i = 0; i < MOTOR_COUNT; i++) {
		int32_t permille = (int32_t)duty[i] * 1000 / DUTY_FULL_SCALE;

		if (duty[i] == 0) {
			/* Protocol: duty 0 = brake, unlike motor_set(0) = coast. */
			motor_brake(i);
		} else {
			motor_set(i, permille);
		}
	}
}

static uint8_t handle_config(uint8_t cmd, const uint8_t *payload)
{
	memset(pending_cfg_payload, 0, sizeof(pending_cfg_payload));

	switch (cmd) {
	case URC_CMD_GET_VERSION:
		pending_cfg_payload[0] = URC_FW_VERSION_MAJOR;
		pending_cfg_payload[1] = URC_FW_VERSION_MINOR;
		pending_cfg_payload[2] = URC_FW_VERSION_PATCH;
		return URC_RESULT_OK;

	case URC_CMD_SET_ENABLE:
		if (payload[0] > 1) {
			return URC_RESULT_BAD_PAYLOAD;
		}
		if (payload[0]) {
			drivers_wake();
		} else {
			drivers_sleep();
		}
		return URC_RESULT_OK;

	case URC_CMD_RESET_ENCODERS: {
		uint8_t mask = payload[0];

		if (mask & ~0x0F) {
			return URC_RESULT_BAD_PAYLOAD;
		}
		for (uint8_t i = 0; i < ENCODER_COUNT; i++) {
			if (mask & BIT(i)) {
				encoder_reset(i);
			}
		}
		return URC_RESULT_OK;
	}

	default:
		return URC_RESULT_BAD_CMD;
	}
}

static void process_command(void)
{
	if (rx_frame.sync != URC_SYNC_CMD ||
	    urc_crc8_frame(&rx_frame) != rx_frame.crc) {
		atomic_or(&status_flags, URC_STATUS_CMD_CRC_ERROR);
		return;
	}

	atomic_and(&status_flags, ~URC_STATUS_CMD_CRC_ERROR);
	atomic_set(&last_frame_ms, (int32_t)k_uptime_get_32());
	atomic_set(&seq_echo, rx_frame.seq);

	{
		/* Read packed duty array into an aligned local first. */
		int16_t duty[4];

		memcpy(duty, rx_frame.duty, sizeof(duty));
		apply_duties(duty);
	}

	if (rx_frame.cmd != URC_CMD_CYCLIC && pending_cfg_cmd == 0) {
		pending_cfg_result = handle_config(rx_frame.cmd, rx_frame.payload);
		pending_cfg_cmd = rx_frame.cmd;
	}
}

static void prepare_telemetry(void)
{
	uint32_t status = (uint32_t)atomic_get(&status_flags);

	memset(&tx_frame, 0, sizeof(tx_frame));
	tx_frame.sync = URC_SYNC_TLM;
	tx_frame.seq_echo = (uint8_t)atomic_get(&seq_echo);

	if (pending_cfg_cmd != 0) {
		tx_frame.status = (uint8_t)(status | URC_STATUS_CONFIG_ACK);
		tx_frame.cfg.cmd_echo = pending_cfg_cmd;
		tx_frame.cfg.result = pending_cfg_result;
		memcpy(tx_frame.cfg.payload, pending_cfg_payload,
		       sizeof(tx_frame.cfg.payload));
		pending_cfg_cmd = 0;
	} else {
		tx_frame.status = (uint8_t)status;
		for (uint8_t i = 0; i < ENCODER_COUNT; i++) {
			int32_t count;

			encoder_get_count(i, &count);
			tx_frame.enc[i] = count;
		}
	}

	tx_frame.crc = urc_crc8_frame(&tx_frame);
}

static void watchdog_check(void)
{
	uint32_t now = k_uptime_get_32();
	uint32_t last = (uint32_t)atomic_get(&last_frame_ms);
	bool stopped = (atomic_get(&status_flags) & URC_STATUS_WATCHDOG_STOPPED);

	if (now - last >= WATCHDOG_TIMEOUT_MS) {
		if (!stopped) {
			for (uint8_t i = 0; i < MOTOR_COUNT; i++) {
				motor_coast(i);
			}
			atomic_or(&status_flags, URC_STATUS_WATCHDOG_STOPPED);
		}
	} else if (stopped) {
		/* Auto-recover: valid frames are flowing again. */
		atomic_and(&status_flags, ~URC_STATUS_WATCHDOG_STOPPED);
	}
}

static void bridge_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	for (;;) {
		prepare_telemetry();

		/* Peripheral: blocks until the controller clocks a full frame. */
		int ret = spi_transceive(spi_dev, &spi_cfg, &tx_bufs, &rx_bufs);

		/*
		 * In slave mode spi_transceive() returns the number of frames
		 * received (>= 0) on success, NOT 0. Only a negative value is an
		 * actual error. Treating the positive frame count as an error
		 * skips process_command() entirely (no seq_echo, no config
		 * handling) while telemetry keeps streaming.
		 */
		if (ret < 0) {
			printk("bridge: spi_transceive failed: %d\n", ret);
			k_msleep(1);
			continue;
		}

		process_command();
		watchdog_check();
	}
}

static void watchdog_timer_fn(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	watchdog_check();
}

K_TIMER_DEFINE(watchdog_timer, watchdog_timer_fn, NULL);

#define BRIDGE_STACK_SIZE 2048
#define BRIDGE_PRIORITY 5

K_THREAD_DEFINE(bridge_tid, BRIDGE_STACK_SIZE, bridge_thread, NULL, NULL,
		NULL, BRIDGE_PRIORITY, 0, -1);

int bridge_init(void)
{
	if (!device_is_ready(spi_dev)) {
		printk("bridge: SPI device not ready\n");
		return -ENODEV;
	}

	atomic_set(&status_flags, 0);
	// Start in watchdog-tripped state so motors stay off until the first valid frame arrives.
	atomic_or(&status_flags, URC_STATUS_WATCHDOG_STOPPED);
	atomic_set(&last_frame_ms, (int32_t)k_uptime_get_32());
	atomic_set(&seq_echo, 0);
	pending_cfg_cmd = 0;

	k_timer_start(&watchdog_timer, K_MSEC(WATCHDOG_TIMEOUT_MS), K_MSEC(WATCHDOG_TIMEOUT_MS / 2));
	k_thread_start(bridge_tid);

	return 0;
}
