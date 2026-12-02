/*
 * Host-native ASan/UBSan test suite for morse_usb_proto + sdio_morse
 * against a mock MM6108 SDIO slave.
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "morse_usb_proto.h"

#define MOCK_MEM_SIZE (256U * 1024U)
#define MOCK_BASE_A   0x80100000U
#define MOCK_BASE_B   0x10050000U

typedef struct {
	bool has_dctrl2;
	bool reset_asserted;
	bool wake_high;
	bool busy_high;
	bool busy_auto_assert_on_wake;
	uint32_t busy_assert_delay_ms;
	uint32_t wake_started_ms;
	bool wake_pending_busy;

	bool powered;
	bool clock_en;
	bool four_bit;
	bool high_speed;
	uint32_t clock_hz;
	uint32_t now_ms;

	bool sdio_irq_masked;
	bool sdio_dat1_low;

	/* SDIO card state */
	uint8_t cccr[0x220];
	uint32_t fn_base[3];
	uint8_t fn_access[3];
	uint8_t mem_a[MOCK_MEM_SIZE]; /* 0x80100000..0x8013FFFF */
	uint8_t mem_b[MOCK_MEM_SIZE]; /* 0x10050000..0x1008FFFF */

	/* Fault injection / telemetry */
	int inject_cmd52_timeout_count;
	int inject_cmd53_err_once;
	bool inject_double_read_once;
	uint32_t cmd52_window_writes;
	uint32_t cmd53_calls;
	uint32_t non_pow2_cmd53_seen;
	uint32_t reset_pulses;
	uint32_t abort_writes;
	uint8_t last_abort_fn;

	/* USB mock state */
	uint8_t *armed_out_buf;
	uint16_t armed_out_len;
	bool out_armed;

	uint8_t last_in_buf[MORSE_USB_MAX_XFER_SIZE];
	uint16_t last_in_len;
	bool in_pending;

	uint8_t last_int_buf[MORSE_USB_INT_SIZE];
	uint32_t int_count;
	bool int_pending;

	uint32_t remote_wakeup_count;
	morse_usb_proto_t *proto;
} mock_hw_t;

static void write_le32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xFFU);
	p[1] = (uint8_t)((v >> 8) & 0xFFU);
	p[2] = (uint8_t)((v >> 16) & 0xFFU);
	p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static uint8_t *mock_translate(mock_hw_t *m, uint8_t fn, uint32_t off)
{
	uint32_t full = (m->fn_base[fn] & 0xFFFF0000U) | (off & 0xFFFFU);

	if (full >= MOCK_BASE_A && full < MOCK_BASE_A + MOCK_MEM_SIZE) {
		return &m->mem_a[full - MOCK_BASE_A];
	}
	if (full >= MOCK_BASE_B && full < MOCK_BASE_B + MOCK_MEM_SIZE) {
		return &m->mem_b[full - MOCK_BASE_B];
	}
	return NULL;
}

static bool mock_has_dctrl2(void *ctx)
{
	return ((mock_hw_t *)ctx)->has_dctrl2;
}

static void mock_set_reset(void *ctx, bool asserted)
{
	mock_hw_t *m = (mock_hw_t *)ctx;

	if (asserted && !m->reset_asserted) {
		m->reset_pulses++;
		memset(m->cccr, 0, sizeof(m->cccr));
		m->cccr[0x13] = 0x01U; /* SHS = 1 */
		m->fn_base[1] = 0U;
		m->fn_base[2] = 0U;
	}
	m->reset_asserted = asserted;
}

static void mock_set_wake(void *ctx, bool high)
{
	mock_hw_t *m = (mock_hw_t *)ctx;

	if (high && !m->wake_high && m->busy_auto_assert_on_wake) {
		if (m->busy_assert_delay_ms == 0U) {
			m->busy_high = true;
			m->wake_pending_busy = false;
		} else {
			m->wake_started_ms = m->now_ms;
			m->wake_pending_busy = true;
		}
	} else if (!high) {
		m->wake_pending_busy = false;
		if (m->busy_auto_assert_on_wake) {
			m->busy_high = false;
		}
	}
	m->wake_high = high;
}

static bool mock_get_busy(void *ctx)
{
	mock_hw_t *m = (mock_hw_t *)ctx;

	if (m->wake_pending_busy &&
	    (uint32_t)(m->now_ms - m->wake_started_ms) >= m->busy_assert_delay_ms) {
		m->busy_high = true;
		m->wake_pending_busy = false;
	}
	return m->busy_high;
}

static void mock_set_power(void *ctx, bool on)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	m->powered = on;
	m->clock_en = on;
	m->sdio_irq_masked = true;
}

static void mock_set_clock_en(void *ctx, bool enable)
{
	((mock_hw_t *)ctx)->clock_en = enable;
}

static void mock_set_bus_width(void *ctx, bool four_bit, bool high_speed)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	m->four_bit = four_bit;
	m->high_speed = high_speed;
}

static void mock_set_clock(void *ctx, uint32_t hz)
{
	((mock_hw_t *)ctx)->clock_hz = hz;
}

static void mock_delay_ms(void *ctx, uint32_t ms)
{
	((mock_hw_t *)ctx)->now_ms += ms;
}

static uint32_t mock_millis(void *ctx)
{
	return ((mock_hw_t *)ctx)->now_ms;
}

static int mock_send_cmd(void *ctx, uint8_t cmd_idx, uint32_t arg,
			 sdio_resp_type_t resp_type, uint32_t *resp_out)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	(void)resp_type;

	if (cmd_idx == 0U) {
		*resp_out = 0U;
		return SDIO_OK;
	}
	if (cmd_idx == 5U) {
		*resp_out = (arg == 0U) ? 0x00300000U : (0x80300000U | (1U << 31));
		return SDIO_OK;
	}
	if (cmd_idx == 3U) {
		*resp_out = 0x00010000U;
		return SDIO_OK;
	}
	if (cmd_idx == 7U) {
		*resp_out = 0U;
		return SDIO_OK;
	}
	if (cmd_idx == 52U) {
		bool write = (arg >> 31) != 0U;
		uint8_t fn = (uint8_t)((arg >> 28) & 0x7U);
		uint32_t addr = (arg >> 9) & 0x1FFFFU;
		uint8_t wval = (uint8_t)(arg & 0xFFU);

		if (m->inject_cmd52_timeout_count > 0) {
			m->inject_cmd52_timeout_count--;
			return SDIO_ERR_CMD_TIMEOUT;
		}

		if (fn == 0U) {
			assert(addr < sizeof(m->cccr));
			if (write) {
				m->cccr[addr] = wval;
				if (addr == 0x02U) {
					m->cccr[0x03U] = wval;
				}
				if (addr == 0x06U) {
					m->abort_writes++;
					m->last_abort_fn = wval;
				}
			}
			*resp_out = m->cccr[addr];
			return SDIO_OK;
		}

		assert(fn == 1U || fn == 2U);
		if (addr >= 0x10000U && addr <= 0x10002U) {
			if (write) {
				m->cmd52_window_writes++;
				if (addr == 0x10000U) {
					m->fn_base[fn] = (m->fn_base[fn] & 0xFF00FFFFU) | ((uint32_t)wval << 16);
				} else if (addr == 0x10001U) {
					m->fn_base[fn] = (m->fn_base[fn] & 0x00FFFFFFU) | ((uint32_t)wval << 24);
				} else {
					m->fn_access[fn] = wval;
				}
			}
			*resp_out = 0U;
			return SDIO_OK;
		}

		uint8_t *cell = mock_translate(m, fn, addr);
		assert(cell != NULL);
		if (write) {
			*cell = wval;
		}
		*resp_out = *cell;
		return SDIO_OK;
	}

	return SDIO_ERR_CMD_TIMEOUT;
}

static bool is_pow2(uint32_t v)
{
	return v != 0U && (v & (v - 1U)) == 0U;
}

static int mock_cmd53_read(void *ctx, uint32_t arg, uint16_t blksz,
			   bool block_mode, uint32_t total_len,
			   uint8_t *buf, uint32_t *resp_out)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	uint8_t fn = (uint8_t)((arg >> 28) & 0x7U);
	uint32_t off = (arg >> 9) & 0x1FFFFU;
	(void)blksz;

	m->cmd53_calls++;
	if (!block_mode && !is_pow2(total_len)) {
		m->non_pow2_cmd53_seen++;
		assert(m->has_dctrl2);
	}

	if (m->inject_cmd53_err_once != SDIO_OK) {
		int err = m->inject_cmd53_err_once;
		m->inject_cmd53_err_once = SDIO_OK;
		*resp_out = 0U;
		return err;
	}

	uint8_t *src = mock_translate(m, fn, off);
	assert(src != NULL);
	memcpy(buf, src, total_len);

	if (m->inject_double_read_once && total_len >= 8U) {
		m->inject_double_read_once = false;
		memcpy(buf + 4, buf, 4); /* Corrupt second word with duplicate of first */
	}

	*resp_out = 0U;
	return SDIO_OK;
}

static int mock_cmd53_write(void *ctx, uint32_t arg, uint16_t blksz,
			    bool block_mode, uint32_t total_len,
			    const uint8_t *buf, uint32_t *resp_out)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	uint8_t fn = (uint8_t)((arg >> 28) & 0x7U);
	uint32_t off = (arg >> 9) & 0x1FFFFU;
	(void)blksz;

	m->cmd53_calls++;
	if (!block_mode && !is_pow2(total_len)) {
		m->non_pow2_cmd53_seen++;
		assert(m->has_dctrl2);
	}

	if (m->inject_cmd53_err_once != SDIO_OK) {
		int err = m->inject_cmd53_err_once;
		m->inject_cmd53_err_once = SDIO_OK;
		*resp_out = 0U;
		return err;
	}

	uint8_t *dst = mock_translate(m, fn, off);
	assert(dst != NULL);
	memcpy(dst, buf, total_len);

	/* If host writes 0xDEAD to MM6108_REG_RESET, simulate chip wiping SDIO windows */
	uint32_t full = (m->fn_base[fn] & 0xFFFF0000U) | (off & 0xFFFFU);
	if (full == MM6108_REG_RESET && total_len == 4U) {
		uint32_t val = (uint32_t)buf[0] | ((uint32_t)buf[1] << 8) |
			       ((uint32_t)buf[2] << 16) | ((uint32_t)buf[3] << 24);
		if (val == MM6108_REG_RESET_VALUE) {
			m->fn_base[1] = 0U;
			m->fn_base[2] = 0U;
		}
	}

	*resp_out = 0U;
	return SDIO_OK;
}

static void mock_mask_sdio_irq(void *ctx, bool enable)
{
	((mock_hw_t *)ctx)->sdio_irq_masked = !enable;
}

static bool mock_recheck_sdio_irq(void *ctx)
{
	mock_hw_t *m = (mock_hw_t *)ctx;

	if (m->sdio_dat1_low) {
		return true;
	}
	m->sdio_irq_masked = false;
	return false;
}

static const sdio_hal_ops_t mock_hal_ops = {
	.has_dctrl2       = mock_has_dctrl2,
	.set_reset        = mock_set_reset,
	.set_wake         = mock_set_wake,
	.get_busy         = mock_get_busy,
	.set_power        = mock_set_power,
	.set_clock_en     = mock_set_clock_en,
	.set_bus_width    = mock_set_bus_width,
	.set_clock        = mock_set_clock,
	.delay_ms         = mock_delay_ms,
	.millis           = mock_millis,
	.send_cmd         = mock_send_cmd,
	.cmd53_read       = mock_cmd53_read,
	.cmd53_write      = mock_cmd53_write,
	.mask_sdio_irq    = mock_mask_sdio_irq,
	.recheck_sdio_irq = mock_recheck_sdio_irq,
};

static bool usb_arm_bulk_out(void *ctx, uint8_t *buf, uint16_t len)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	m->armed_out_buf = buf;
	m->armed_out_len = len;
	m->out_armed = true;
	return true;
}

static bool usb_send_bulk_in(void *ctx, const uint8_t *buf, uint16_t len)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	assert(len <= sizeof(m->last_in_buf));
	memcpy(m->last_in_buf, buf, len);
	m->last_in_len = len;
	m->in_pending = true;
	return true;
}

static bool usb_send_int_in(void *ctx, const uint8_t *buf, uint16_t len)
{
	mock_hw_t *m = (mock_hw_t *)ctx;
	assert(len == MORSE_USB_INT_SIZE);
	memcpy(m->last_int_buf, buf, len);
	m->int_count++;
	m->int_pending = true;
	return true;
}

static void usb_remote_wakeup(void *ctx)
{
	((mock_hw_t *)ctx)->remote_wakeup_count++;
}

static const morse_usb_ops_t mock_usb_ops = {
	.arm_bulk_out  = usb_arm_bulk_out,
	.send_bulk_in  = usb_send_bulk_in,
	.send_int_in   = usb_send_int_in,
	.remote_wakeup = usb_remote_wakeup,
};

static void host_send_cmd(mock_hw_t *m, uint32_t dir, uint32_t addr, uint32_t len)
{
	assert(m->out_armed);
	assert(m->armed_out_len >= MORSE_USB_CMD_SIZE);
	write_le32(&m->armed_out_buf[0], dir);
	write_le32(&m->armed_out_buf[4], addr);
	write_le32(&m->armed_out_buf[8], len);
	m->out_armed = false;
	morse_usb_proto_on_bulk_out(m->proto, true, MORSE_USB_CMD_SIZE);
}

static void host_write(mock_hw_t *m, uint32_t addr, const uint8_t *data, uint32_t len)
{
	host_send_cmd(m, MORSE_USB_WRITE, addr, len);
	assert(m->out_armed);
	assert(m->armed_out_len == len);
	memcpy(m->armed_out_buf, data, len);
	m->out_armed = false;
	morse_usb_proto_on_bulk_out(m->proto, true, len);
	morse_usb_proto_poll(m->proto);
	assert(m->out_armed);
}

static void host_read(mock_hw_t *m, uint32_t addr, uint8_t *out, uint32_t len)
{
	host_send_cmd(m, MORSE_USB_READ, addr, len);
	morse_usb_proto_poll(m->proto);
	assert(m->in_pending);
	assert(m->last_in_len == len);
	memcpy(out, m->last_in_buf, len);
	m->in_pending = false;
	morse_usb_proto_on_bulk_in(m->proto, true, len);
	assert(m->out_armed);
}

static void setup_bridge(mock_hw_t *m, morse_usb_proto_t *p, bool has_dctrl2, bool enable_hs)
{
	memset(m, 0, sizeof(*m));
	m->has_dctrl2 = has_dctrl2;
	m->cccr[0x13] = 0x01U; /* SHS = 1 */
	m->proto = p;

	morse_usb_proto_init(p, &mock_hal_ops, m, &mock_usb_ops, m, enable_hs);
	morse_usb_proto_on_configured(p, 512U);
	morse_usb_proto_poll(p);

	assert(p->sdio.card_ready);
	assert(m->powered);
	assert(m->four_bit);
	assert(m->high_speed == enable_hs);
	assert(m->clock_hz == (enable_hs ? 48000000U : 24000000U));
	assert(m->cccr[0x02] == 0x06U);
	assert(m->cccr[0x04] == 0x03U);
	assert(m->cccr[0x110] == 0x00U && m->cccr[0x111] == 0x02U);
	assert(m->cccr[0x210] == 0x00U && m->cccr[0x211] == 0x02U);
	assert(m->out_armed);
}

static void test_basic_rw_and_dctrl2(bool has_dctrl2, bool enable_hs)
{
	mock_hw_t m;
	morse_usb_proto_t p;
	setup_bridge(&m, &p, has_dctrl2, enable_hs);

	/* 32-bit register write & read */
	uint8_t reg_w[4] = { 0x78, 0x56, 0x34, 0x12 };
	uint8_t reg_r[4] = { 0 };
	host_write(&m, 0x10054d20U, reg_w, 4U);
	host_read(&m, 0x10054d20U, reg_r, 4U);
	assert(memcmp(reg_w, reg_r, 4U) == 0);

	/* Window caching: second access in same 64 KiB page should do 0 CMD52 window writes */
	uint32_t prev_writes = m.cmd52_window_writes;
	host_read(&m, 0x10054d40U, reg_r, 4U);
	assert(m.cmd52_window_writes == prev_writes);

	/* Unaligned 3-byte write & read via CMD52 (<= 4B register/small accesses ignored by LED stats) */
	assert(p.stat_tx_bytes == 0U);
	assert(p.stat_rx_bytes == 0U);
	uint8_t u_w[3] = { 0xAA, 0xBB, 0xCC };
	uint8_t u_r[3] = { 0 };
	host_write(&m, 0x80100001U, u_w, 3U);
	host_read(&m, 0x80100001U, u_r, 3U);
	assert(memcmp(u_w, u_r, 3U) == 0);
	assert(p.stat_tx_bytes == 0U);
	assert(p.stat_rx_bytes == 0U);

	/* Non-power-of-2 4-byte-aligned transfer (12 bytes) */
	uint8_t np2_w[12];
	uint8_t np2_r[12];
	for (uint32_t i = 0; i < sizeof(np2_w); i++) {
		np2_w[i] = (uint8_t)(i + 0x10U);
	}
	host_write(&m, 0x80100100U, np2_w, sizeof(np2_w));
	host_read(&m, 0x80100100U, np2_r, sizeof(np2_r));
	assert(memcmp(np2_w, np2_r, sizeof(np2_w)) == 0);
	assert(p.stat_tx_bytes == sizeof(np2_w));
	assert(p.stat_rx_bytes == sizeof(np2_r));
	if (has_dctrl2) {
		assert(m.non_pow2_cmd53_seen > 0U);
	} else {
		assert(m.non_pow2_cmd53_seen == 0U);
	}

	/* Max 16 KiB transfer crossing a 64 KiB boundary (0x8010E000 .. 0x80111FFF) */
	uint8_t big_w[MORSE_USB_MAX_XFER_SIZE];
	uint8_t big_r[MORSE_USB_MAX_XFER_SIZE];
	for (uint32_t i = 0; i < sizeof(big_w); i++) {
		big_w[i] = (uint8_t)((i * 73U + (i >> 8)) & 0xFFU);
	}
	host_write(&m, 0x8010E000U, big_w, sizeof(big_w));
	host_read(&m, 0x8010E000U, big_r, sizeof(big_r));
	assert(memcmp(big_w, big_r, sizeof(big_w)) == 0);
	assert(p.stat_sdio_errors == 0U);
}

static void test_quirks_and_resets(void)
{
	mock_hw_t m;
	morse_usb_proto_t p;
	setup_bridge(&m, &p, false, false);

	/* bus_double_read recovery on >= 8 byte read */
	uint8_t expected[16];
	uint8_t got[16];
	for (uint32_t i = 0; i < sizeof(expected); i++) {
		expected[i] = (uint8_t)(0x40U + i);
	}
	host_write(&m, 0x80101000U, expected, sizeof(expected));
	m.inject_double_read_once = true;
	host_read(&m, 0x80101000U, got, sizeof(got));
	assert(memcmp(expected, got, sizeof(expected)) == 0);

	/* Digital reset snooping (0x10054050 = 0xDEAD) invalidates host cached windows */
	uint8_t dead[4] = { 0xAD, 0xDE, 0x00, 0x00 };
	host_write(&m, MM6108_REG_RESET, dead, 4U);
	assert(p.sdio.func1_base == MORSE_SDIO_BASE_ADDR_UNSET);
	assert(p.sdio.func2_base == MORSE_SDIO_BASE_ADDR_UNSET);
	/* Next read re-programs window and succeeds even though mock wiped fn_base */
	uint8_t val[4] = { 0x55, 0x66, 0x77, 0x88 };
	memcpy(&m.mem_b[0x4d20U], val, 4U);
	uint8_t got_val[4] = { 0 };
	host_read(&m, 0x10054d20U, got_val, 4U);
	assert(memcmp(val, got_val, 4U) == 0);

	/* Transient CMD52 timeout retry */
	m.inject_cmd52_timeout_count = 2;
	host_read(&m, 0x80101000U, got, 16U);
	assert(memcmp(expected, got, 16U) == 0);
	assert(p.stat_sdio_errors == 0U);

	/* MORSE_USB_RESET hard-resets & re-initializes SDIO */
	uint32_t prev_resets = m.reset_pulses;
	host_send_cmd(&m, MORSE_USB_RESET, 0U, 0U);
	morse_usb_proto_poll(&p);
	assert(m.reset_pulses == prev_resets + 1U);
	assert(p.sdio.card_ready);
	assert(m.out_armed);
}

static void test_irq_storm_suppression(void)
{
	mock_hw_t m;
	morse_usb_proto_t p;
	setup_bridge(&m, &p, true, true);

	/* Simulate SDIO_IRQHandler firing while DAT1 is low */
	m.sdio_dat1_low = true;
	m.sdio_irq_masked = true;
	morse_usb_proto_notify_sdio_irq(&p);

	morse_usb_proto_poll(&p);
	assert(m.int_count == 1U);
	assert(m.int_pending);
	m.int_pending = false;
	morse_usb_proto_on_int_in(&p, true, MORSE_USB_INT_SIZE);

	/* Subsequent polls before host reads status must NOT spam EP1 IN */
	morse_usb_proto_poll(&p);
	morse_usb_proto_poll(&p);
	assert(m.int_count == 1U);

	/* Host reads status while DAT1 is still low -> recheck re-triggers once */
	uint8_t dummy[4];
	host_read(&m, 0x10054d20U, dummy, 4U);
	morse_usb_proto_poll(&p);
	assert(m.int_count == 2U);
	m.int_pending = false;
	morse_usb_proto_on_int_in(&p, true, MORSE_USB_INT_SIZE);

	/* Now DAT1 clears; next host read re-enables SDIOITIE without extra INT IN */
	m.sdio_dat1_low = false;
	host_read(&m, 0x10054d20U, dummy, 4U);
	morse_usb_proto_poll(&p);
	assert(m.int_count == 2U);
	assert(!m.sdio_irq_masked);
}

static void test_powersave_wake_busy(void)
{
	mock_hw_t m;
	morse_usb_proto_t p;
	setup_bridge(&m, &p, true, false);
	m.busy_auto_assert_on_wake = true;
	m.busy_assert_delay_ms = 5U;

	/* 1. Host suspends while MM_BUSY is low -> MM_WAKE LOW, clock off, windows cleared */
	morse_usb_proto_on_usb_suspend(&p, true, true);
	assert(p.sdio.chip_asleep);
	assert(!m.wake_high);
	assert(!m.clock_en);
	assert(m.sdio_irq_masked);

	/* 2. Host resumes -> MM_WAKE HIGH, waits early for MM_BUSY (5 ms < 20 ms) */
	uint32_t t0 = m.now_ms;
	morse_usb_proto_on_usb_suspend(&p, false, false);
	assert(!p.sdio.chip_asleep);
	assert(m.wake_high);
	assert(m.clock_en);
	assert(!m.sdio_irq_masked);
	assert((m.now_ms - t0) == 5U);

	/* 3. Host suspends again, this time MM_BUSY never asserts on wake -> 20 ms fallback */
	m.busy_auto_assert_on_wake = false;
	m.busy_high = false;
	morse_usb_proto_on_usb_suspend(&p, true, true);
	assert(p.sdio.chip_asleep);

	t0 = m.now_ms;
	morse_usb_proto_on_usb_suspend(&p, false, false);
	assert(!p.sdio.chip_asleep);
	assert((m.now_ms - t0) == MM6108_WARM_BOOT_TIME_MS);

	/* 4. Chip-initiated async wake while USB suspended -> remote wakeup + INT IN on resume */
	morse_usb_proto_on_usb_suspend(&p, true, true);
	assert(p.sdio.chip_asleep);
	m.busy_high = true;
	morse_usb_proto_poll(&p);
	assert(!p.sdio.chip_asleep);
	assert(m.wake_high);
	assert(m.remote_wakeup_count == 1U);

	/* Immediate poll within 50 ms debounce must not double-pulse remote wakeup */
	m.now_ms += 10U;
	morse_usb_proto_poll(&p);
	assert(m.remote_wakeup_count == 1U);

	/* Host resumes -> INT IN fires so morse_usb_irq_work runs */
	morse_usb_proto_on_usb_suspend(&p, false, false);
	morse_usb_proto_poll(&p);
	assert(m.int_count == 1U);
	m.int_pending = false;
	morse_usb_proto_on_int_in(&p, true, MORSE_USB_INT_SIZE);

	/* 5. Suspend race: MM_BUSY already high at suspend entry -> immediate remote wakeup */
	m.now_ms += 100U;
	m.busy_high = true;
	morse_usb_proto_on_usb_suspend(&p, true, true);
	assert(!p.sdio.chip_asleep);
	assert(m.remote_wakeup_count == 2U);
}

static void test_error_recovery(void)
{
	mock_hw_t m;
	morse_usb_proto_t p;
	setup_bridge(&m, &p, true, false);

	/* 1. CMD53 write data error triggers CCCR ABORT for Func1 */
	uint8_t val4[4] = { 0x11, 0x22, 0x33, 0x44 };
	m.inject_cmd53_err_once = SDIO_ERR_DAT_CRC;
	host_write(&m, 0x10054d20U, val4, 4U);
	assert(m.abort_writes == 1U);
	assert(m.last_abort_fn == 1U);

	/* 2. CMD53 read data error triggers CCCR ABORT for Func2 */
	uint8_t buf8[8] = { 0 };
	m.inject_cmd53_err_once = SDIO_ERR_DAT_TIMEOUT;
	host_read(&m, 0x80101000U, buf8, 8U);
	assert(m.abort_writes == 2U);
	assert(m.last_abort_fn == 2U);

	/* 3. CMD53 command timeout does NOT trigger CCCR ABORT */
	m.inject_cmd53_err_once = SDIO_ERR_CMD_TIMEOUT;
	host_read(&m, 0x80101000U, buf8, 8U);
	assert(m.abort_writes == 2U);

	/* 4. 0xDEAD write while card_ready == false still hard-resets & clears IRQ flags */
	uint32_t prev_resets = m.reset_pulses;
	p.sdio.card_ready = false;
	p.sdio_irq_pending = true;
	p.irq_awaiting_host_ack = true;
	p.pending_async_wake_irq = true;

	uint8_t dead[4] = { 0xAD, 0xDE, 0x00, 0x00 };
	host_write(&m, MM6108_REG_RESET, dead, 4U);
	assert(m.reset_pulses == prev_resets + 1U);
	assert(p.sdio.card_ready);
	assert(!p.sdio_irq_pending);
	assert(!p.irq_awaiting_host_ack);
	assert(!p.pending_async_wake_irq);

	/* Normal R/W works after recovery */
	uint8_t got4[4] = { 0 };
	host_write(&m, 0x10054d20U, val4, 4U);
	host_read(&m, 0x10054d20U, got4, 4U);
	assert(memcmp(val4, got4, 4U) == 0);

	/* 5. Failed 0xDEAD SDIO write hard-resets card & clears stale USB IRQ flags,
	 *    while leaving SDIO IRQ unmasked and functional afterwards.
	 */
	host_write(&m, 0x80100000U, val4, 4U); /* Move Func1 window away from 0x10050000 */
	m.inject_cmd52_timeout_count = 4;      /* Exhaust BASE_SET_MAX_RETRIES (0..3) */
	m.sdio_irq_masked = true;
	p.sdio_irq_pending = true;
	p.irq_awaiting_host_ack = true;
	p.pending_async_wake_irq = true;
	prev_resets = m.reset_pulses;

	host_write(&m, MM6108_REG_RESET, dead, 4U);
	assert(m.reset_pulses == prev_resets + 1U);
	assert(p.sdio.card_ready);
	assert(!p.sdio_irq_pending);
	assert(!p.irq_awaiting_host_ack);
	assert(!p.pending_async_wake_irq);
	assert(!m.sdio_irq_masked);

	/* Subsequent SDIO IRQ still delivers EP1 INT IN to host */
	uint32_t prev_ints = m.int_count;
	m.sdio_dat1_low = true;
	m.sdio_irq_masked = true;
	morse_usb_proto_notify_sdio_irq(&p);
	morse_usb_proto_poll(&p);
	assert(m.int_count == prev_ints + 1U);
	assert(m.int_pending);
	m.int_pending = false;
	morse_usb_proto_on_int_in(&p, true, MORSE_USB_INT_SIZE);

	/* 6. Healthy sleeping card survives USB reset without hard-resetting */
	m.sdio_dat1_low = false;
	host_read(&m, 0x10054d20U, got4, 4U);
	morse_usb_proto_on_usb_suspend(&p, true, true);
	assert(p.sdio.chip_asleep);
	m.sdio_irq_masked = true;
	p.sdio_irq_pending = true;
	prev_resets = m.reset_pulses;

	morse_usb_proto_on_usb_reset(&p);
	assert(m.reset_pulses == prev_resets);
	morse_usb_proto_on_configured(&p, 512U);
	morse_usb_proto_poll(&p);
	assert(m.reset_pulses == prev_resets);
	assert(p.sdio.card_ready);
	assert(!p.sdio.chip_asleep);
	assert(!m.sdio_irq_masked);
	assert(m.out_armed);

	host_write(&m, 0x10054d20U, val4, 4U);
	host_read(&m, 0x10054d20U, got4, 4U);
	assert(memcmp(val4, got4, 4U) == 0);

	prev_ints = m.int_count;
	m.sdio_dat1_low = true;
	m.sdio_irq_masked = true;
	morse_usb_proto_notify_sdio_irq(&p);
	morse_usb_proto_poll(&p);
	assert(m.int_count == prev_ints + 1U);
	assert(m.int_pending);
	m.int_pending = false;
	morse_usb_proto_on_int_in(&p, true, MORSE_USB_INT_SIZE);

	/* 7. Unresponsive card on USB reset falls back to hard reset */
	m.sdio_dat1_low = false;
	m.inject_cmd52_timeout_count = 1;
	prev_resets = m.reset_pulses;

	morse_usb_proto_on_usb_reset(&p);
	morse_usb_proto_on_configured(&p, 512U);
	morse_usb_proto_poll(&p);
	assert(m.reset_pulses == prev_resets + 1U);
	assert(p.sdio.card_ready);
	assert(!m.sdio_irq_masked);
	assert(m.out_armed);

	host_write(&m, 0x10054d20U, val4, 4U);
	host_read(&m, 0x10054d20U, got4, 4U);
	assert(memcmp(val4, got4, 4U) == 0);
}

int main(void)
{
	test_basic_rw_and_dctrl2(true, false);
	test_basic_rw_and_dctrl2(false, true);
	test_quirks_and_resets();
	test_irq_storm_suppression();
	test_powersave_wake_busy();
	test_error_recovery();

	printf("All morse_usb_proto tests passed.\n");
	return 0;
}
