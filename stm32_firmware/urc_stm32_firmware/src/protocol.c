#include "protocol.h"

#include <string.h>
#include <zephyr/sys/crc.h>

uint8_t urc_crc8_frame(const void *frame)
{
	uint8_t buf[URC_FRAME_LEN];

	memcpy(buf, frame, URC_FRAME_LEN);
	return crc8(buf, URC_FRAME_LEN - 1, 0x07, 0x00, false);
}
