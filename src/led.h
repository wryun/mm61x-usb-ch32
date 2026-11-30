/*
 * LED status driver for CH32V305 Morse MM6108 USB-SDIO bridge.
 */

#ifndef LED_H_
#define LED_H_

#include <stdint.h>

#include "morse_usb_proto.h"

void led_init(void);
void led_poll(const morse_usb_proto_t *proto, uint32_t now_ms);

#endif /* LED_H_ */
