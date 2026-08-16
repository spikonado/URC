#ifndef URC_BRIDGE_H_
#define URC_BRIDGE_H_

/**
 * Start the SPI bridge to the ESP32 controller. Spawns a thread that runs the
 * prepare-tx / transceive / process-rx loop and a 500 ms comms watchdog
 * that coasts all motors when the link goes silent.
 *
 * Requires motor_init() and encoder_init() to have succeeded first.
 *
 * @return 0 on success, negative errno on failure
 */
int bridge_init(void);

#endif /* URC_BRIDGE_H_ */
