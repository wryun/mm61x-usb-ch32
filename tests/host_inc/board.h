/*
 * Minimal host-test stub for board.h when compiling src/usb_descriptors.c on host.
 */

#ifndef HOST_BOARD_H_
#define HOST_BOARD_H_

#include <stdbool.h>
#include <stdint.h>

void board_read_uid(uint32_t uid[3]);
void board_set_mm_wake(bool high);
bool board_get_mm_busy(void);

#endif /* HOST_BOARD_H_ */
