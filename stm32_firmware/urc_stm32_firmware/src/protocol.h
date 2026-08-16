#ifndef URC_PROTOCOL_H_
#define URC_PROTOCOL_H_

#include <stddef.h>
#include <stdint.h>

/*
 * URC ESP32-S3 <-> STM32G431 SPI link framing. See
 * docs/esp32_stm32_spi_protocol.md. Little-endian, fixed 20-byte frames.
 */

#define URC_FRAME_LEN 20

#define URC_SYNC_CMD 0xA5 /* controller -> peripheral */
#define URC_SYNC_TLM 0x5A /* peripheral -> controller */

/* cmd field values (byte 1 of a command frame) */
#define URC_CMD_CYCLIC 0x00
#define URC_CMD_GET_VERSION 0x01
#define URC_CMD_SET_ENABLE 0x02
#define URC_CMD_RESET_ENCODERS 0x03

/* status byte bits (byte 1 of a telemetry frame) */
#define URC_STATUS_WATCHDOG_STOPPED BIT(0)
#define URC_STATUS_CMD_CRC_ERROR BIT(1)
#define URC_STATUS_CONFIG_ACK BIT(2)

/* result byte values in a config response */
#define URC_RESULT_OK 0x00
#define URC_RESULT_BAD_CMD 0x01
#define URC_RESULT_BAD_PAYLOAD 0x02

#define URC_FW_VERSION_MAJOR 0
#define URC_FW_VERSION_MINOR 1
#define URC_FW_VERSION_PATCH 0

struct urc_cmd_frame {
	uint8_t sync;
	uint8_t cmd;
	uint8_t seq;
	int16_t duty[4];
	uint8_t payload[8];
	uint8_t crc;
} __packed;

struct urc_tlm_frame {
	uint8_t sync;
	uint8_t status;
	uint8_t seq_echo;
	union {
		int32_t enc[4];
		struct {
			uint8_t cmd_echo;
			uint8_t result;
			uint8_t payload[6];
			uint8_t rsvd[8];
		} __packed cfg;
	};
	uint8_t crc;
} __packed;

_Static_assert(sizeof(struct urc_cmd_frame) == URC_FRAME_LEN,
	       "command frame must be 20 bytes");
_Static_assert(sizeof(struct urc_tlm_frame) == URC_FRAME_LEN,
	       "telemetry frame must be 20 bytes");

/*
 * CRC-8/SMBus: poly 0x07, init 0x00. Copies the packed frame to a byte
 * buffer first — passing the packed struct by value is ABI-unsafe (the
 * telemetry union is misaligned) and produced CRC 0x00 on the wire.
 */
uint8_t urc_crc8_frame(const void *frame);

#endif /* URC_PROTOCOL_H_ */
