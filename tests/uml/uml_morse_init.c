/*
 * User-Mode Linux /init harness for end-to-end testing of src/morse_usb_proto.c,
 * src/sdio_morse.c, and src/usb_descriptors.c against real out-of-tree
 * morse.ko (CONFIG_MORSE_USB=y) over Linux vhci-hcd.
 */

#define _GNU_SOURCE

#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/reboot.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "board.h"
#include "morse_usb_proto.h"
#include "tusb.h"

/* -------------------------------------------------------------------------- */
/* TinyUSB / board stubs for real src/usb_descriptors.c                       */
/* -------------------------------------------------------------------------- */

#define USB_SPEED_FULL_VAL 2U
#define USB_SPEED_HIGH_VAL 3U

static volatile uint32_t g_active_usb_speed = USB_SPEED_HIGH_VAL;

void board_read_uid(uint32_t uid[3])
{
	uid[0] = 0x554D4C31U; /* "UML1" */
	uid[1] = 0x4D4D3631U; /* "MM61" */
	uid[2] = 0x30383031U; /* "0801" */
}

tusb_speed_t tud_speed_get(void)
{
	return (g_active_usb_speed == USB_SPEED_HIGH_VAL) ? TUSB_SPEED_HIGH : TUSB_SPEED_FULL;
}

/* -------------------------------------------------------------------------- */
/* Helpers                                                                    */
/* -------------------------------------------------------------------------- */

static uint16_t get_le16(const uint8_t *p)
{
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t get_le32(const uint8_t *p)
{
	return (uint32_t)p[0] |
	       ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) |
	       ((uint32_t)p[3] << 24);
}

static void put_le16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)(v & 0xFFU);
	p[1] = (uint8_t)(v >> 8);
}

static void put_le32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v & 0xFFU);
	p[1] = (uint8_t)((v >> 8) & 0xFFU);
	p[2] = (uint8_t)((v >> 16) & 0xFFU);
	p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static uint32_t get_be32(const uint8_t *p)
{
	return ((uint32_t)p[0] << 24) |
	       ((uint32_t)p[1] << 16) |
	       ((uint32_t)p[2] << 8) |
	       (uint32_t)p[3];
}

static void put_be32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)((v >> 24) & 0xFFU);
	p[1] = (uint8_t)((v >> 16) & 0xFFU);
	p[2] = (uint8_t)((v >> 8) & 0xFFU);
	p[3] = (uint8_t)(v & 0xFFU);
}

static uint64_t monotonic_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static void sleep_ms(uint32_t ms)
{
	struct timespec ts;
	ts.tv_sec = (time_t)(ms / 1000U);
	ts.tv_nsec = (long)((ms % 1000U) * 1000000UL);
	while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {
	}
}

/* -------------------------------------------------------------------------- */
/* Mock MM6108 SDIO Slave                                                     */
/* -------------------------------------------------------------------------- */

#define MM6108_DMEM_BASE         0x80100000U
#define MM6108_DMEM_SIZE         (256U * 1024U)
#define MM6108_HOST_TABLE_ADDR   0x80120000U
#define MM6108_EXT_TABLE_ADDR    0x80120100U

#define MM6108_REG_APPS_BOOT     0x10054020U
#define MM6108_REG_RESET         0x10054050U
#define MM6108_REG_CLK_CTRL      0x1005406CU
#define MM6108_REG_OTP_DATA_4    0x10054128U /* 0x10054118 + 4 * 4 */
#define MM6108_REG_CHIP_ID       0x10054D20U
#define MM6108_REG_MANIFEST_PTR  0x10054D40U
#define MM6108_REG_AON_LATCH     0x1005807CU
#define MM6108_REG_AON_0         0x10058094U
#define MM6108_REG_AON_1         0x10058098U
#define MM6108_REG_INT1_STS      0x100A6050U
#define MM6108_REG_INT1_SET      0x100A6054U
#define MM6108_REG_INT1_CLR      0x100A6058U
#define MM6108_REG_INT1_EN       0x100A605CU
#define MM6108_REG_INT2_CLR      0x100A6068U
#define MM6108_REG_MSI           0x02000000U

#define MM6108A2_CHIP_ID_VAL     0x00000406U
#define MM6108_HOST_MAGIC        0xDEADBEEFU
#define MM6108_FW_SEMVER_VAL     ((57U << 22) | (20U << 10) | 0U)

typedef struct {
	pthread_mutex_t lock;
	bool has_dctrl2;
	bool inject_double_read_once;

	bool reset_asserted;
	bool wake_high;
	bool busy_high;
	bool powered;
	bool clock_en;
	bool four_bit;
	bool high_speed;
	uint32_t clock_hz;
	bool hw_sdioitie_masked;

	uint8_t cccr[0x220];
	uint32_t fn_base[3];
	uint8_t fn_access[3];
	uint8_t dmem[MM6108_DMEM_SIZE];

	uint32_t apps_boot_addr;
	uint32_t clk_ctrl;
	uint32_t aon_latch;
	uint32_t aon[2];
	uint32_t manifest_ptr;
	uint32_t int1_sts;
	uint32_t int1_en;

	uint32_t reset_assert_count;
	uint32_t digital_reset_count;
	uint32_t msi_count;
	uint32_t irq_cleared_count;
	uint32_t cmd53_block_reads;
	uint32_t cmd53_block_writes;
	uint32_t non_pow2_cmd53_seen;

	bool proto_card_ready;
	uint32_t proto_usb_bytes;
	uint32_t proto_tx_bytes;
	uint32_t proto_rx_bytes;
	uint32_t proto_sdio_errors;
} mock_mm6108_t;

static void mm6108_populate_host_table_locked(mock_mm6108_t *c)
{
	uint32_t ht_off = MM6108_HOST_TABLE_ADDR - MM6108_DMEM_BASE;
	uint8_t *ht = &c->dmem[ht_off];
	memset(ht, 0, 128U);

	/* struct host_table */
	put_le32(&ht[0x00], MM6108_HOST_MAGIC);
	put_le32(&ht[0x04], MM6108_FW_SEMVER_VAL);
	put_le32(&ht[0x08], 0U);                 /* host_flags */
	put_le32(&ht[0x0C], 1U);                 /* firmware_flags: MORSE_FW_FLAGS_SUPPORT_S1G */
	put_le32(&ht[0x10], 0U);                 /* memcmd_cmd_addr */
	put_le32(&ht[0x14], 0U);                 /* memcmd_resp_addr */
	put_le32(&ht[0x18], MM6108_EXT_TABLE_ADDR);
	put_le32(&ht[0x1C], 4U);                 /* chip_if.pager_count */

	/* 4 x struct morse_pager_hw_entry (12B each) starting at +0x20 */
	const struct {
		uint8_t flags;
		uint32_t pop_addr;
		uint32_t push_addr;
	} entries[4] = {
		{ 1U | 8U, 0x80121000U, 0x80121004U }, /* TO_HOST | POPULATED */
		{ 1U | 4U, 0x80121010U, 0x80121014U }, /* TO_HOST | FREE */
		{ 2U | 8U, 0x80121020U, 0x80121024U }, /* TO_CHIP | POPULATED */
		{ 2U | 4U, 0x80121030U, 0x80121034U }, /* TO_CHIP | FREE */
	};
	for (int i = 0; i < 4; i++) {
		uint8_t *e = &ht[0x20 + i * 12];
		e[0] = entries[i].flags;
		e[1] = 0U;
		put_le16(&e[2], 2048U);
		put_le32(&e[4], entries[i].pop_addr);
		put_le32(&e[8], entries[i].push_addr);
	}

	/* struct extended_host_table at MM6108_EXT_TABLE_ADDR */
	uint32_t ext_off = MM6108_EXT_TABLE_ADDR - MM6108_DMEM_BASE;
	uint8_t *ext = &c->dmem[ext_off];
	put_le32(&ext[0], 10U); /* length: 4 + 6 */
	ext[4] = 0x02U;
	ext[5] = 0x11U;
	ext[6] = 0x22U;
	ext[7] = 0x33U;
	ext[8] = 0x44U;
	ext[9] = 0x55U;
}

static void mm6108_reset_internal(mock_mm6108_t *c)
{
	memset(c->cccr, 0, sizeof(c->cccr));
	c->cccr[0x13] = 0x01U; /* SHS = 1 */
	c->fn_base[1] = 0U;
	c->fn_base[2] = 0U;
	c->fn_access[1] = 0U;
	c->fn_access[2] = 0U;
	c->manifest_ptr = 0U;
	c->int1_sts = 0U;
	c->int1_en = 0U;
}

static void mm6108_init(mock_mm6108_t *c, bool has_dctrl2)
{
	memset(c, 0, sizeof(*c));
	pthread_mutex_init(&c->lock, NULL);
	c->has_dctrl2 = has_dctrl2;
	c->clock_hz = 400000U;
	c->hw_sdioitie_masked = true;
	mm6108_reset_internal(c);
}

static bool mm6108_irq_asserted_locked(const mock_mm6108_t *c)
{
	return (c->cccr[0x04] & 0x03U) == 0x03U &&
	       (c->int1_sts & c->int1_en) != 0U;
}

static uint32_t mm6108_full_addr_locked(const mock_mm6108_t *c, uint8_t fn, uint32_t off)
{
	return (c->fn_base[fn] & 0xFFFF0000U) | (off & 0xFFFFU);
}

static uint32_t mm6108_read_reg32_locked(const mock_mm6108_t *c, uint32_t addr)
{
	switch (addr) {
	case MM6108_REG_CHIP_ID:
		return MM6108A2_CHIP_ID_VAL;
	case MM6108_REG_OTP_DATA_4: {
		/* board_type = 0x0001, country = "AU" -> (1 | (21 << 5)) << 16 */
		uint32_t country = 1U | (21U << 5);
		return 0x0001U | (country << 16);
	}
	case MM6108_REG_MANIFEST_PTR:
		return c->manifest_ptr;
	case MM6108_REG_APPS_BOOT:
		return c->apps_boot_addr;
	case MM6108_REG_CLK_CTRL:
		return c->clk_ctrl;
	case MM6108_REG_AON_LATCH:
		return c->aon_latch;
	case MM6108_REG_AON_0:
		return c->aon[0];
	case MM6108_REG_AON_1:
		return c->aon[1];
	case MM6108_REG_INT1_STS:
		return c->int1_sts;
	case MM6108_REG_INT1_EN:
		return c->int1_en;
	default:
		if (addr >= MM6108_DMEM_BASE && addr + 4U <= MM6108_DMEM_BASE + MM6108_DMEM_SIZE) {
			return get_le32(&c->dmem[addr - MM6108_DMEM_BASE]);
		}
		return 0U;
	}
}

static void mm6108_write_reg32_locked(mock_mm6108_t *c, uint32_t addr, uint32_t val)
{
	switch (addr) {
	case MM6108_REG_RESET:
		if (val == MM6108_REG_RESET_VALUE) {
			c->digital_reset_count++;
			c->fn_base[1] = 0U;
			c->fn_base[2] = 0U;
			c->manifest_ptr = 0U;
		}
		break;
	case MM6108_REG_APPS_BOOT:
		c->apps_boot_addr = val;
		break;
	case MM6108_REG_CLK_CTRL:
		c->clk_ctrl = val;
		break;
	case MM6108_REG_AON_LATCH:
		c->aon_latch = val;
		break;
	case MM6108_REG_AON_0:
		c->aon[0] = val;
		break;
	case MM6108_REG_AON_1:
		c->aon[1] = val;
		break;
	case MM6108_REG_MANIFEST_PTR:
		c->manifest_ptr = val;
		break;
	case MM6108_REG_INT1_SET:
		c->int1_sts |= val;
		break;
	case MM6108_REG_INT1_CLR:
		if ((c->int1_sts & val) != 0U) {
			c->irq_cleared_count++;
		}
		c->int1_sts &= ~val;
		break;
	case MM6108_REG_INT1_EN:
		c->int1_en = val;
		break;
	case MM6108_REG_INT2_CLR:
		break;
	case MM6108_REG_MSI:
		if (val != 0U) {
			c->msi_count++;
			mm6108_populate_host_table_locked(c);
			c->manifest_ptr = MM6108_HOST_TABLE_ADDR;
		}
		break;
	default:
		if (addr >= MM6108_DMEM_BASE && addr + 4U <= MM6108_DMEM_BASE + MM6108_DMEM_SIZE) {
			put_le32(&c->dmem[addr - MM6108_DMEM_BASE], val);
		}
		break;
	}
}

static uint8_t mm6108_rw_byte_locked(mock_mm6108_t *c, uint8_t fn, uint32_t addr,
				     bool write, uint8_t wdata, bool *ok)
{
	*ok = true;
	if (fn == 0U) {
		if (addr >= sizeof(c->cccr)) {
			*ok = false;
			return 0U;
		}
		if (write) {
			c->cccr[addr] = wdata;
			if (addr == 0x02U) {
				c->cccr[0x03U] = wdata;
			}
		}
		return c->cccr[addr];
	}

	if (fn > 2U) {
		*ok = false;
		return 0U;
	}

	if (addr >= 0x10000U && addr <= 0x10002U) {
		if (write) {
			if (addr == 0x10000U) {
				c->fn_base[fn] = (c->fn_base[fn] & 0xFF00FFFFU) |
						 ((uint32_t)wdata << 16);
			} else if (addr == 0x10001U) {
				c->fn_base[fn] = (c->fn_base[fn] & 0x00FFFFFFU) |
						 ((uint32_t)wdata << 24);
			} else {
				c->fn_access[fn] = wdata;
			}
		}
		return 0U;
	}

	uint32_t full = mm6108_full_addr_locked(c, fn, addr);
	if (full >= MM6108_DMEM_BASE && full < MM6108_DMEM_BASE + MM6108_DMEM_SIZE) {
		uint32_t off = full - MM6108_DMEM_BASE;
		if (write) {
			c->dmem[off] = wdata;
		}
		return c->dmem[off];
	}

	uint32_t aligned = full & ~3U;
	uint32_t shift = (full & 3U) * 8U;
	uint32_t v = mm6108_read_reg32_locked(c, aligned);
	if (write) {
		v = (v & ~(0xFFU << shift)) | ((uint32_t)wdata << shift);
		mm6108_write_reg32_locked(c, aligned, v);
	}
	return (uint8_t)((v >> shift) & 0xFFU);
}

/* -------------------------------------------------------------------------- */
/* USB/IP Virtual Device Server Hosting Real morse_usb_proto                  */
/* -------------------------------------------------------------------------- */

#define USBIP_CMD_SUBMIT 0x00000001U
#define USBIP_CMD_UNLINK 0x00000002U
#define USBIP_RET_SUBMIT 0x00000003U
#define USBIP_RET_UNLINK 0x00000004U
#define USBIP_DIR_OUT    0x00000000U
#define USBIP_DIR_IN     0x00000001U

typedef struct usbip_urb_node {
	uint32_t seqnum;
	uint32_t direction;
	uint32_t ep;
	uint32_t len;
	uint32_t off;
	uint8_t *buf;
	struct usbip_urb_node *next;
} usbip_urb_node_t;

typedef struct {
	int sock_fd;
	int wake_pipe[2];
	uint32_t usb_speed;
	uint16_t bulk_mps;

	pthread_t thread;
	bool thread_started;

	mock_mm6108_t card;
	morse_usb_proto_t proto;

	bool out_armed;
	uint8_t *out_buf;
	uint16_t out_cap;

	bool in_pending;
	const uint8_t *in_ptr;
	uint16_t in_len;

	bool int_pending;
	const uint8_t *int_ptr;
	uint16_t int_len;

	usbip_urb_node_t *out_head;
	usbip_urb_node_t *out_tail;
	usbip_urb_node_t *in_head;
	usbip_urb_node_t *in_tail;
	usbip_urb_node_t *int_head;
	usbip_urb_node_t *int_tail;
} uml_server_t;

static void urb_queue_push(usbip_urb_node_t **head, usbip_urb_node_t **tail, usbip_urb_node_t *n)
{
	n->next = NULL;
	if (*tail != NULL) {
		(*tail)->next = n;
	} else {
		*head = n;
	}
	*tail = n;
}

static usbip_urb_node_t *urb_queue_pop(usbip_urb_node_t **head, usbip_urb_node_t **tail)
{
	usbip_urb_node_t *n = *head;
	if (n == NULL) {
		return NULL;
	}
	*head = n->next;
	if (*head == NULL) {
		*tail = NULL;
	}
	n->next = NULL;
	return n;
}

static bool urb_queue_remove_seq(usbip_urb_node_t **head, usbip_urb_node_t **tail, uint32_t seqnum)
{
	usbip_urb_node_t *prev = NULL;
	usbip_urb_node_t *cur = *head;
	while (cur != NULL) {
		if (cur->seqnum == seqnum) {
			if (prev != NULL) {
				prev->next = cur->next;
			} else {
				*head = cur->next;
			}
			if (*tail == cur) {
				*tail = prev;
			}
			free(cur->buf);
			free(cur);
			return true;
		}
		prev = cur;
		cur = cur->next;
	}
	return false;
}

static void urb_queue_free_all(usbip_urb_node_t **head, usbip_urb_node_t **tail)
{
	while (*head != NULL) {
		usbip_urb_node_t *n = urb_queue_pop(head, tail);
		free(n->buf);
		free(n);
	}
}

static void server_wake(uml_server_t *srv, char code)
{
	ssize_t r = write(srv->wake_pipe[1], &code, 1U);
	(void)r;
}

static void check_card_irq_edge_locked(uml_server_t *srv)
{
	if (!srv->card.powered) {
		return;
	}
	if (!srv->card.hw_sdioitie_masked && mm6108_irq_asserted_locked(&srv->card)) {
		srv->card.hw_sdioitie_masked = true;
		morse_usb_proto_notify_sdio_irq(&srv->proto);
		server_wake(srv, 'W');
	}
}

/* HAL callbacks */
static bool hal_has_dctrl2(void *ctx)
{
	return ((uml_server_t *)ctx)->card.has_dctrl2;
}

static void hal_set_reset(void *ctx, bool asserted)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	if (asserted && !srv->card.reset_asserted) {
		srv->card.reset_assert_count++;
		mm6108_reset_internal(&srv->card);
	}
	srv->card.reset_asserted = asserted;
	pthread_mutex_unlock(&srv->card.lock);
}

static void hal_set_wake(void *ctx, bool high)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	srv->card.wake_high = high;
	pthread_mutex_unlock(&srv->card.lock);
}

static bool hal_get_busy(void *ctx)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	bool busy = srv->card.busy_high;
	pthread_mutex_unlock(&srv->card.lock);
	return busy;
}

static void hal_set_power(void *ctx, bool on)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	srv->card.powered = on;
	srv->card.clock_en = on;
	srv->card.hw_sdioitie_masked = !on;
	if (!on) {
		mm6108_reset_internal(&srv->card);
	}
	pthread_mutex_unlock(&srv->card.lock);
}

static void hal_set_clock_en(void *ctx, bool enable)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	srv->card.clock_en = enable;
	pthread_mutex_unlock(&srv->card.lock);
}

static void hal_set_bus_width(void *ctx, bool four_bit, bool high_speed)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	srv->card.four_bit = four_bit;
	srv->card.high_speed = high_speed;
	pthread_mutex_unlock(&srv->card.lock);
}

static void hal_set_clock(void *ctx, uint32_t hz)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	srv->card.clock_hz = hz ? hz : 400000U;
	pthread_mutex_unlock(&srv->card.lock);
}

static void hal_delay_ms(void *ctx, uint32_t ms)
{
	(void)ctx;
	(void)ms;
}

static uint32_t hal_millis(void *ctx)
{
	(void)ctx;
	return (uint32_t)monotonic_ms();
}

static int hal_send_cmd(void *ctx, uint8_t cmd_idx, uint32_t arg,
			sdio_resp_type_t resp_type, uint32_t *resp_out)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	if (resp_out != NULL) {
		*resp_out = 0U;
	}

	pthread_mutex_lock(&srv->card.lock);

	int err = SDIO_OK;
	switch (cmd_idx) {
	case 0U:
		assert(resp_type == SDIO_RESP_NONE);
		mm6108_reset_internal(&srv->card);
		break;
	case 5U:
		assert(resp_type == SDIO_RESP_SHORT_NOCRC);
		*resp_out = ((arg != 0U) ? (1U << 31) : 0U) | 0x20300000U;
		break;
	case 3U:
		assert(resp_type == SDIO_RESP_SHORT_CRC);
		*resp_out = 0x00010000U;
		break;
	case 7U:
		assert(resp_type == SDIO_RESP_SHORT_CRC);
		*resp_out = 0x00001E00U;
		break;
	case 52U: {
		assert(resp_type == SDIO_RESP_SHORT_CRC);
		bool rw = ((arg >> 31) & 1U) != 0U;
		uint8_t fn = (uint8_t)((arg >> 28) & 0x7U);
		uint32_t addr = (arg >> 9) & 0x1FFFFU;
		uint8_t wdata = (uint8_t)(arg & 0xFFU);
		bool ok = false;
		uint8_t rdata = mm6108_rw_byte_locked(&srv->card, fn, addr, rw, wdata, &ok);
		if (!ok) {
			err = SDIO_ERR_CMD_TIMEOUT;
		} else {
			*resp_out = 0x00001000U | rdata;
		}
		break;
	}
	default:
		assert(resp_type == SDIO_RESP_SHORT_CRC);
		*resp_out = 0x00001000U;
		break;
	}

	check_card_irq_edge_locked(srv);
	pthread_mutex_unlock(&srv->card.lock);
	return err;
}

static bool is_pow2(uint32_t v)
{
	return v != 0U && (v & (v - 1U)) == 0U;
}

static int hal_cmd53_read(void *ctx, uint32_t arg, uint16_t blksz,
			  bool block_mode, uint32_t total_len,
			  uint8_t *buf, uint32_t *resp_out)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	uint8_t fn = (uint8_t)((arg >> 28) & 0x7U);
	bool incr = ((arg >> 26) & 1U) != 0U;
	uint32_t addr = (arg >> 9) & 0x1FFFFU;

	if (!block_mode) {
		assert(srv->card.has_dctrl2 || is_pow2(blksz));
	}

	pthread_mutex_lock(&srv->card.lock);

	if (block_mode) {
		srv->card.cmd53_block_reads++;
	} else if (!is_pow2(total_len)) {
		srv->card.non_pow2_cmd53_seen++;
	}

	uint32_t full = mm6108_full_addr_locked(&srv->card, fn, addr);
	if (total_len == 4U && (full & 3U) == 0U &&
	    (full < MM6108_DMEM_BASE || full >= MM6108_DMEM_BASE + MM6108_DMEM_SIZE)) {
		put_le32(buf, mm6108_read_reg32_locked(&srv->card, full));
	} else {
		for (uint32_t i = 0U; i < total_len; i++) {
			uint32_t a = incr ? (addr + i) : addr;
			bool ok = false;
			buf[i] = mm6108_rw_byte_locked(&srv->card, fn, a, false, 0U, &ok);
			if (!ok) {
				pthread_mutex_unlock(&srv->card.lock);
				return SDIO_ERR_DAT_TIMEOUT;
			}
		}
	}

	if (srv->card.inject_double_read_once && total_len >= 8U) {
		srv->card.inject_double_read_once = false;
		memcpy(buf + 4, buf, 4U);
	}

	*resp_out = 0x00001000U;
	check_card_irq_edge_locked(srv);
	pthread_mutex_unlock(&srv->card.lock);
	return SDIO_OK;
}

static int hal_cmd53_write(void *ctx, uint32_t arg, uint16_t blksz,
			   bool block_mode, uint32_t total_len,
			   const uint8_t *buf, uint32_t *resp_out)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	uint8_t fn = (uint8_t)((arg >> 28) & 0x7U);
	bool incr = ((arg >> 26) & 1U) != 0U;
	uint32_t addr = (arg >> 9) & 0x1FFFFU;

	if (!block_mode) {
		assert(srv->card.has_dctrl2 || is_pow2(blksz));
	}

	pthread_mutex_lock(&srv->card.lock);

	if (block_mode) {
		srv->card.cmd53_block_writes++;
	} else if (!is_pow2(total_len)) {
		srv->card.non_pow2_cmd53_seen++;
	}

	uint32_t full = mm6108_full_addr_locked(&srv->card, fn, addr);
	if (total_len == 4U && (full & 3U) == 0U &&
	    (full < MM6108_DMEM_BASE || full >= MM6108_DMEM_BASE + MM6108_DMEM_SIZE)) {
		mm6108_write_reg32_locked(&srv->card, full, get_le32(buf));
	} else {
		for (uint32_t i = 0U; i < total_len; i++) {
			uint32_t a = incr ? (addr + i) : addr;
			bool ok = false;
			(void)mm6108_rw_byte_locked(&srv->card, fn, a, true, buf[i], &ok);
			if (!ok) {
				pthread_mutex_unlock(&srv->card.lock);
				return SDIO_ERR_DAT_TIMEOUT;
			}
		}
	}

	*resp_out = 0x00001000U;
	check_card_irq_edge_locked(srv);
	pthread_mutex_unlock(&srv->card.lock);
	return SDIO_OK;
}

static void hal_mask_sdio_irq(void *ctx, bool enable)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	srv->card.hw_sdioitie_masked = !enable;
	pthread_mutex_unlock(&srv->card.lock);
}

static bool hal_recheck_sdio_irq(void *ctx)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	pthread_mutex_lock(&srv->card.lock);
	bool still = mm6108_irq_asserted_locked(&srv->card);
	if (!still) {
		srv->card.hw_sdioitie_masked = false;
	}
	pthread_mutex_unlock(&srv->card.lock);
	return still;
}

static const sdio_hal_ops_t g_uml_hal_ops = {
	.has_dctrl2       = hal_has_dctrl2,
	.set_reset        = hal_set_reset,
	.set_wake         = hal_set_wake,
	.get_busy         = hal_get_busy,
	.set_power        = hal_set_power,
	.set_clock_en     = hal_set_clock_en,
	.set_bus_width    = hal_set_bus_width,
	.set_clock        = hal_set_clock,
	.delay_ms         = hal_delay_ms,
	.millis           = hal_millis,
	.send_cmd         = hal_send_cmd,
	.cmd53_read       = hal_cmd53_read,
	.cmd53_write      = hal_cmd53_write,
	.mask_sdio_irq    = hal_mask_sdio_irq,
	.recheck_sdio_irq = hal_recheck_sdio_irq,
};

/* USB ops */
static bool usb_arm_bulk_out(void *ctx, uint8_t *buf, uint16_t len)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	assert(!srv->out_armed);
	srv->out_armed = true;
	srv->out_buf = buf;
	srv->out_cap = len;
	return true;
}

static bool usb_send_bulk_in(void *ctx, const uint8_t *buf, uint16_t len)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	assert(!srv->in_pending);
	srv->in_pending = true;
	srv->in_ptr = buf;
	srv->in_len = len;
	return true;
}

static bool usb_send_int_in(void *ctx, const uint8_t *buf, uint16_t len)
{
	uml_server_t *srv = (uml_server_t *)ctx;
	assert(!srv->int_pending);
	srv->int_pending = true;
	srv->int_ptr = buf;
	srv->int_len = len;
	return true;
}

static void usb_remote_wakeup(void *ctx)
{
	(void)ctx;
}

static const morse_usb_ops_t g_uml_usb_ops = {
	.arm_bulk_out  = usb_arm_bulk_out,
	.send_bulk_in  = usb_send_bulk_in,
	.send_int_in   = usb_send_int_in,
	.remote_wakeup = usb_remote_wakeup,
};

/* Socket I/O */
static bool read_exact(int fd, void *buf, size_t len)
{
	uint8_t *p = (uint8_t *)buf;
	size_t off = 0U;
	while (off < len) {
		ssize_t r = read(fd, p + off, len - off);
		if (r < 0) {
			if (errno == EINTR) {
				continue;
			}
			return false;
		}
		if (r == 0) {
			return false;
		}
		off += (size_t)r;
	}
	return true;
}

static bool write_exact(int fd, const void *buf, size_t len)
{
	const uint8_t *p = (const uint8_t *)buf;
	size_t off = 0U;
	while (off < len) {
		ssize_t w = write(fd, p + off, len - off);
		if (w < 0) {
			if (errno == EINTR) {
				continue;
			}
			return false;
		}
		off += (size_t)w;
	}
	return true;
}

static bool send_ret_submit(int fd, uint32_t seqnum, int32_t status,
			    int32_t actual_length, const void *in_data, size_t in_len)
{
	uint8_t pdu[48];
	memset(pdu, 0, sizeof(pdu));
	put_be32(pdu + 0, USBIP_RET_SUBMIT);
	put_be32(pdu + 4, seqnum);
	put_be32(pdu + 20, (uint32_t)status);
	put_be32(pdu + 24, (uint32_t)actual_length);
	if (!write_exact(fd, pdu, sizeof(pdu))) {
		return false;
	}
	if (in_data != NULL && in_len > 0U) {
		if (!write_exact(fd, in_data, in_len)) {
			return false;
		}
	}
	return true;
}

static bool send_ret_unlink(int fd, uint32_t seqnum, int32_t status)
{
	uint8_t pdu[48];
	memset(pdu, 0, sizeof(pdu));
	put_be32(pdu + 0, USBIP_RET_UNLINK);
	put_be32(pdu + 4, seqnum);
	put_be32(pdu + 20, (uint32_t)status);
	return write_exact(fd, pdu, sizeof(pdu));
}

static void handle_ep0_control(uml_server_t *srv, uint32_t seqnum,
			       const uint8_t setup[8], uint32_t transfer_len)
{
	uint8_t bmRequestType = setup[0];
	uint8_t bRequest      = setup[1];
	uint16_t wValue       = get_le16(&setup[2]);
	uint16_t wIndex       = get_le16(&setup[4]);
	uint16_t wLength      = get_le16(&setup[6]);
	bool dir_in           = (bmRequestType & 0x80U) != 0U;

	if ((bmRequestType & 0x60U) == 0x00U) {
		if (bmRequestType == 0x80U && bRequest == 0x06U) {
			uint8_t desc_type = (uint8_t)(wValue >> 8);
			uint8_t desc_idx  = (uint8_t)(wValue & 0xFFU);
			const uint8_t *ptr = NULL;
			uint16_t avail = 0U;

			switch (desc_type) {
			case TUSB_DESC_DEVICE:
				ptr = tud_descriptor_device_cb();
				avail = ptr ? ptr[0] : 0U;
				break;
			case TUSB_DESC_CONFIGURATION:
				ptr = tud_descriptor_configuration_cb(desc_idx);
				avail = ptr ? get_le16(&ptr[2]) : 0U;
				break;
			case TUSB_DESC_STRING: {
				const uint16_t *s = tud_descriptor_string_cb(desc_idx, wIndex);
				if (s != NULL) {
					ptr = (const uint8_t *)s;
					avail = (uint16_t)(s[0] & 0xFFU);
				}
				break;
			}
			case TUSB_DESC_DEVICE_QUALIFIER:
				ptr = tud_descriptor_device_qualifier_cb();
				avail = ptr ? ptr[0] : 0U;
				break;
			case TUSB_DESC_OTHER_SPEED_CONFIG:
				ptr = tud_descriptor_other_speed_configuration_cb(desc_idx);
				avail = ptr ? get_le16(&ptr[2]) : 0U;
				break;
			default:
				break;
			}

			if (ptr == NULL || avail == 0U) {
				send_ret_submit(srv->sock_fd, seqnum, -EPIPE, 0, NULL, 0U);
				return;
			}
			uint16_t max_len = (wLength < transfer_len) ? wLength : (uint16_t)transfer_len;
			uint16_t copy = (avail < max_len) ? avail : max_len;
			send_ret_submit(srv->sock_fd, seqnum, 0, (int32_t)copy, ptr, copy);
			return;
		}

		if (bmRequestType == 0x00U && bRequest == 0x05U) { /* SET_ADDRESS */
			send_ret_submit(srv->sock_fd, seqnum, 0, 0, NULL, 0U);
			return;
		}

		if (bmRequestType == 0x00U && bRequest == 0x09U) { /* SET_CONFIGURATION */
			srv->bulk_mps = (srv->usb_speed == USB_SPEED_HIGH_VAL) ? 512U : 64U;
			morse_usb_proto_on_configured(&srv->proto, srv->bulk_mps);
			send_ret_submit(srv->sock_fd, seqnum, 0, 0, NULL, 0U);
			return;
		}

		if (dir_in && bRequest == 0x00U) { /* GET_STATUS */
			const uint8_t st[2] = { 0U, 0U };
			uint16_t copy = (wLength < 2U) ? wLength : 2U;
			send_ret_submit(srv->sock_fd, seqnum, 0, (int32_t)copy, st, copy);
			return;
		}

		if (!dir_in && (bRequest == 0x01U || bRequest == 0x03U || bRequest == 0x0BU)) {
			/* CLEAR_FEATURE / SET_FEATURE / SET_INTERFACE */
			send_ret_submit(srv->sock_fd, seqnum, 0, 0, NULL, 0U);
			return;
		}
	}

	send_ret_submit(srv->sock_fd, seqnum, -EPIPE, 0, NULL, 0U);
}

static bool pump_usb_queues(uml_server_t *srv)
{
	bool did = false;

	/* EP2 OUT */
	while (srv->out_armed && srv->out_head != NULL) {
		usbip_urb_node_t *u = srv->out_head;
		uint32_t rem = u->len - u->off;
		uint32_t take = (rem < srv->out_cap) ? rem : srv->out_cap;
		if (take > 0U) {
			memcpy(srv->out_buf, u->buf + u->off, take);
		}
		u->off += take;
		srv->out_armed = false;

		if (u->off == u->len) {
			usbip_urb_node_t *done = urb_queue_pop(&srv->out_head, &srv->out_tail);
			send_ret_submit(srv->sock_fd, done->seqnum, 0, (int32_t)done->len, NULL, 0U);
			free(done->buf);
			free(done);
		}
		morse_usb_proto_on_bulk_out(&srv->proto, true, take);
		did = true;
	}

	/* EP2 IN (0x82) */
	while (srv->in_pending && srv->in_head != NULL) {
		usbip_urb_node_t *u = srv->in_head;
		uint32_t rem = u->len - u->off;
		uint32_t copy = (srv->in_len < rem) ? srv->in_len : rem;
		if (copy > 0U) {
			memcpy(u->buf + u->off, srv->in_ptr, copy);
		}
		u->off += copy;

		bool short_pkt = (srv->in_len == 0U) || ((srv->in_len % srv->bulk_mps) != 0U);
		bool finished = (u->off == u->len) || short_pkt;
		uint32_t xferred = srv->in_len;
		srv->in_pending = false;

		if (finished) {
			usbip_urb_node_t *done = urb_queue_pop(&srv->in_head, &srv->in_tail);
			send_ret_submit(srv->sock_fd, done->seqnum, 0,
					(int32_t)done->off, done->buf, done->off);
			free(done->buf);
			free(done);
		}
		morse_usb_proto_on_bulk_in(&srv->proto, true, xferred);
		did = true;
	}

	/* EP1 IN (0x81 Interrupt) */
	while (srv->int_pending && srv->int_head != NULL) {
		usbip_urb_node_t *done = urb_queue_pop(&srv->int_head, &srv->int_tail);
		uint32_t copy = (srv->int_len < done->len) ? srv->int_len : done->len;
		srv->int_pending = false;
		send_ret_submit(srv->sock_fd, done->seqnum, 0, (int32_t)copy, srv->int_ptr, copy);
		free(done->buf);
		free(done);
		morse_usb_proto_on_int_in(&srv->proto, true, copy);
		did = true;
	}

	return did;
}

static bool process_one_pdu(uml_server_t *srv)
{
	uint8_t hdr[48];
	if (!read_exact(srv->sock_fd, hdr, sizeof(hdr))) {
		return false;
	}

	uint32_t command   = get_be32(hdr + 0);
	uint32_t seqnum    = get_be32(hdr + 4);
	uint32_t direction = get_be32(hdr + 12);
	uint32_t ep        = get_be32(hdr + 16);

	if (command == USBIP_CMD_UNLINK) {
		uint32_t unlink_seq = get_be32(hdr + 20);
		bool removed = urb_queue_remove_seq(&srv->int_head, &srv->int_tail, unlink_seq) ||
			       urb_queue_remove_seq(&srv->out_head, &srv->out_tail, unlink_seq) ||
			       urb_queue_remove_seq(&srv->in_head, &srv->in_tail, unlink_seq);
		send_ret_unlink(srv->sock_fd, seqnum, removed ? -ECONNRESET : 0);
		return true;
	}

	if (command != USBIP_CMD_SUBMIT) {
		return false;
	}

	int32_t xfer_len_signed = (int32_t)get_be32(hdr + 24);
	uint32_t xfer_len = (xfer_len_signed > 0) ? (uint32_t)xfer_len_signed : 0U;
	uint8_t *out_payload = NULL;

	if (direction == USBIP_DIR_OUT && xfer_len > 0U) {
		out_payload = (uint8_t *)malloc(xfer_len);
		assert(out_payload != NULL);
		if (!read_exact(srv->sock_fd, out_payload, xfer_len)) {
			free(out_payload);
			return false;
		}
	}

	if (ep == 0U) {
		handle_ep0_control(srv, seqnum, &hdr[40], xfer_len);
		free(out_payload);
		return true;
	}

	usbip_urb_node_t *node = (usbip_urb_node_t *)calloc(1U, sizeof(*node));
	assert(node != NULL);
	node->seqnum    = seqnum;
	node->direction = direction;
	node->ep        = ep;
	node->len       = xfer_len;
	node->off       = 0U;

	if (direction == USBIP_DIR_OUT) {
		node->buf = out_payload;
		assert(ep == 2U);
		urb_queue_push(&srv->out_head, &srv->out_tail, node);
	} else {
		node->buf = (xfer_len > 0U) ? (uint8_t *)malloc(xfer_len) : NULL;
		if (xfer_len > 0U) {
			assert(node->buf != NULL);
		}
		if (ep == 1U) {
			urb_queue_push(&srv->int_head, &srv->int_tail, node);
		} else {
			assert(ep == 2U);
			urb_queue_push(&srv->in_head, &srv->in_tail, node);
		}
	}

	return true;
}

static void *udc_thread_fn(void *arg)
{
	uml_server_t *srv = (uml_server_t *)arg;

	for (;;) {
		for (;;) {
			struct pollfd pfd = { .fd = srv->sock_fd, .events = POLLIN, .revents = 0 };
			if (poll(&pfd, 1, 0) <= 0 || (pfd.revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
				break;
			}
			if (!process_one_pdu(srv)) {
				goto out;
			}
		}

		for (int round = 0; round < 256; round++) {
			morse_proto_state_t prev_state = srv->proto.state;
			bool did_usb = pump_usb_queues(srv);
			morse_usb_proto_poll(&srv->proto);
			bool did_after = pump_usb_queues(srv);
			if (!did_usb && !did_after && srv->proto.state == prev_state) {
				break;
			}
		}

		pthread_mutex_lock(&srv->card.lock);
		srv->card.proto_card_ready = srv->proto.sdio.card_ready;
		srv->card.proto_usb_bytes = srv->proto.stat_usb_bytes;
		srv->card.proto_tx_bytes = srv->proto.stat_tx_bytes;
		srv->card.proto_rx_bytes = srv->proto.stat_rx_bytes;
		srv->card.proto_sdio_errors = srv->proto.stat_sdio_errors;
		pthread_mutex_unlock(&srv->card.lock);

		struct pollfd fds[2] = {
			{ .fd = srv->sock_fd,      .events = POLLIN, .revents = 0 },
			{ .fd = srv->wake_pipe[0], .events = POLLIN, .revents = 0 },
		};
		int pr = poll(fds, 2, 2);
		if (pr < 0) {
			if (errno == EINTR) {
				continue;
			}
			break;
		}
		if ((fds[1].revents & POLLIN) != 0) {
			char code;
			while (read(srv->wake_pipe[0], &code, 1U) == 1) {
				if (code == 'I') {
					pthread_mutex_lock(&srv->card.lock);
					srv->card.int1_sts |= (1U << 0); /* rx_data pager IRQ enabled in INT1_EN */
					check_card_irq_edge_locked(srv);
					pthread_mutex_unlock(&srv->card.lock);
				}
			}
		}
		if ((fds[0].revents & (POLLHUP | POLLERR)) != 0 && (fds[0].revents & POLLIN) == 0) {
			break;
		}
	}

out:
	urb_queue_free_all(&srv->out_head, &srv->out_tail);
	urb_queue_free_all(&srv->in_head, &srv->in_tail);
	urb_queue_free_all(&srv->int_head, &srv->int_tail);
	return NULL;
}

static bool server_start(uml_server_t *srv, bool has_dctrl2, bool enable_hs, uint32_t usb_speed)
{
	memset(srv, 0, sizeof(*srv));
	srv->usb_speed = usb_speed;
	g_active_usb_speed = usb_speed;
	mm6108_init(&srv->card, has_dctrl2);

	if (pipe2(srv->wake_pipe, O_NONBLOCK) < 0) {
		perror("pipe2");
		return false;
	}

	int sv[2];
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) < 0) {
		perror("socketpair");
		return false;
	}

	srv->sock_fd = sv[1];
	morse_usb_proto_init(&srv->proto, &g_uml_hal_ops, srv, &g_uml_usb_ops, srv, enable_hs);

	if (pthread_create(&srv->thread, NULL, udc_thread_fn, srv) != 0) {
		perror("pthread_create");
		close(sv[0]);
		close(sv[1]);
		return false;
	}
	srv->thread_started = true;

	int afd = open("/sys/devices/platform/vhci_hcd.0/attach", O_WRONLY);
	if (afd < 0) {
		perror("open vhci_hcd.0/attach");
		close(sv[0]);
		return false;
	}
	char cmd[64];
	int len = snprintf(cmd, sizeof(cmd), "0 %d 1 %u\n", sv[0], usb_speed);
	ssize_t w = write(afd, cmd, (size_t)len);
	int saved_err = errno;
	close(afd);
	close(sv[0]);
	if (w < 0) {
		errno = saved_err;
		perror("write vhci attach");
		return false;
	}
	return true;
}

static void server_stop(uml_server_t *srv)
{
	int dfd = open("/sys/devices/platform/vhci_hcd.0/detach", O_WRONLY);
	if (dfd >= 0) {
		ssize_t w = write(dfd, "0\n", 2U);
		(void)w;
		close(dfd);
	}
	if (srv->thread_started) {
		shutdown(srv->sock_fd, SHUT_RDWR);
		server_wake(srv, 'W');
		pthread_join(srv->thread, NULL);
		srv->thread_started = false;
	}
	if (srv->sock_fd >= 0) {
		close(srv->sock_fd);
		srv->sock_fd = -1;
	}
	if (srv->wake_pipe[0] >= 0) {
		close(srv->wake_pipe[0]);
	}
	if (srv->wake_pipe[1] >= 0) {
		close(srv->wake_pipe[1]);
	}
	pthread_mutex_destroy(&srv->card.lock);
}

/* -------------------------------------------------------------------------- */
/* Sysfs & Module Helpers                                                     */
/* -------------------------------------------------------------------------- */

static bool wait_for_path(const char *path, bool expect_exists, uint32_t timeout_ms)
{
	uint64_t deadline = monotonic_ms() + timeout_ms;
	while (monotonic_ms() < deadline) {
		struct stat st;
		bool exists = (stat(path, &st) == 0);
		if (exists == expect_exists) {
			return true;
		}
		sleep_ms(20U);
	}
	return false;
}

static bool write_sysfs(const char *path, const char *val)
{
	int fd = open(path, O_WRONLY);
	if (fd < 0) {
		fprintf(stderr, "open(%s) failed: %s\n", path, strerror(errno));
		return false;
	}
	size_t len = strlen(val);
	ssize_t w = write(fd, val, len);
	int saved = errno;
	close(fd);
	if (w != (ssize_t)len) {
		fprintf(stderr, "write(%s, %s) failed: %s\n", path, val, strerror(saved));
		return false;
	}
	return true;
}

static bool find_dir_entry(const char *dir_path, const char *must_contain,
			   char *out, size_t out_sz)
{
	DIR *d = opendir(dir_path);
	if (d == NULL) {
		return false;
	}
	bool found = false;
	struct dirent *de;
	while ((de = readdir(d)) != NULL) {
		if (de->d_name[0] == '.') {
			continue;
		}
		if (must_contain != NULL && strstr(de->d_name, must_contain) == NULL) {
			continue;
		}
		snprintf(out, out_sz, "%s", de->d_name);
		found = true;
		break;
	}
	closedir(d);
	return found;
}

static bool load_morse_module(const char *params)
{
	int fd = open("/lib/modules/morse.ko", O_RDONLY);
	if (fd < 0) {
		perror("open /lib/modules/morse.ko");
		return false;
	}
	long ret = syscall(SYS_finit_module, fd, params ? params : "", 0);
	int saved = errno;
	close(fd);
	if (ret != 0) {
		fprintf(stderr, "finit_module(morse.ko, '%s') failed: %s\n",
			params ? params : "", strerror(saved));
		return false;
	}
	return true;
}

static bool unload_morse_module(void)
{
	for (int i = 0; i < 50; i++) {
		if (syscall(SYS_delete_module, "morse", 0) == 0) {
			return true;
		}
		if (errno != EAGAIN && errno != EBUSY) {
			perror("delete_module(morse)");
			return false;
		}
		sleep_ms(50U);
	}
	fprintf(stderr, "Timed out unloading morse.ko\n");
	return false;
}

/* -------------------------------------------------------------------------- */
/* End-to-End UML Test Scenarios                                              */
/* -------------------------------------------------------------------------- */

static bool wait_for_bus_test_done(uml_server_t *srv, uint32_t min_bytes, uint32_t timeout_ms)
{
	uint64_t deadline = monotonic_ms() + timeout_ms;
	while (monotonic_ms() < deadline) {
		pthread_mutex_lock(&srv->card.lock);
		uint32_t tx_b = srv->card.proto_tx_bytes;
		uint32_t rx_b = srv->card.proto_rx_bytes;
		pthread_mutex_unlock(&srv->card.lock);
		if (tx_b >= min_bytes && rx_b >= min_bytes) {
			return true;
		}
		sleep_ms(30U);
	}
	return false;
}

static bool run_scenario_1_bus_test_hs_no_dctrl2(void)
{
	uml_server_t srv;
	printf("UML TEST: Scenario 1 (morse.ko test_mode=5 bus_test over USB HS, DCTRL2=false)...\n");
	fflush(stdout);

	if (!load_morse_module("test_mode=5")) {
		return false;
	}

	if (!server_start(&srv, false, false, USB_SPEED_HIGH_VAL)) {
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	uint64_t deadline = monotonic_ms() + 15000ULL;
	char usb_if[64] = { 0 };
	while (monotonic_ms() < deadline) {
		if (find_dir_entry("/sys/bus/usb/drivers/morse_usb", ":", usb_if, sizeof(usb_if))) {
			break;
		}
		sleep_ms(30U);
	}
	if (usb_if[0] == '\0' || !wait_for_bus_test_done(&srv, 265000U, 15000U)) {
		fprintf(stderr, "Scenario 1: morse_usb bus_test did not complete\n");
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	pthread_mutex_lock(&srv.card.lock);
	bool ready = srv.card.proto_card_ready;
	uint32_t tx_b = srv.card.proto_tx_bytes;
	uint32_t rx_b = srv.card.proto_rx_bytes;
	uint32_t errs = srv.card.proto_sdio_errors;
	uint32_t blk_w = srv.card.cmd53_block_writes;
	uint32_t blk_r = srv.card.cmd53_block_reads;
	uint32_t np2 = srv.card.non_pow2_cmd53_seen;
	pthread_mutex_unlock(&srv.card.lock);

	/* Test unbind / bind (also runs a second bus_test), then unbind cleanly before detach */
	if (!write_sysfs("/sys/bus/usb/drivers/morse_usb/unbind", usb_if) ||
	    !write_sysfs("/sys/bus/usb/drivers/morse_usb/bind", usb_if) ||
	    !wait_for_bus_test_done(&srv, 530000U, 15000U) ||
	    !write_sysfs("/sys/bus/usb/drivers/morse_usb/unbind", usb_if)) {
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	server_stop(&srv);
	if (!unload_morse_module()) {
		return false;
	}

	if (!ready || errs != 0U || np2 != 0U || tx_b < 265000U || rx_b < 265000U ||
	    blk_w < 10U || blk_r < 10U) {
		fprintf(stderr,
			"Scenario 1 check failed: ready=%d errs=%u np2=%u tx=%u rx=%u w=%u r=%u\n",
			ready, errs, np2, tx_b, rx_b, blk_w, blk_r);
		return false;
	}

	printf("UML TEST: Scenario 1 PASS (tx=%u rx=%u blk_w=%u blk_r=%u)\n",
	       tx_b, rx_b, blk_w, blk_r);
	return true;
}

static bool run_scenario_2_full_probe_fw_irq_wlan(void)
{
	uml_server_t srv;
	printf("UML TEST: Scenario 2 (morse.ko normal probe: FW+BCF+0xDEAD+pageset+wlan0+IRQ)...\n");
	fflush(stdout);

	if (!load_morse_module("sdio_reset_time=10 enable_ps=0")) {
		return false;
	}

	if (!server_start(&srv, false, true, USB_SPEED_HIGH_VAL)) {
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	if (!wait_for_path("/sys/class/net/wlan0/address", true, 15000U)) {
		fprintf(stderr, "Scenario 2: /sys/class/net/wlan0/address did not appear\n");
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	char mac[64] = { 0 };
	int mfd = open("/sys/class/net/wlan0/address", O_RDONLY);
	if (mfd < 0) {
		server_stop(&srv);
		unload_morse_module();
		return false;
	}
	ssize_t mr = read(mfd, mac, sizeof(mac) - 1U);
	close(mfd);
	if (mr <= 0 || strncmp(mac, "02:11:22:33:44:55", 17U) != 0) {
		fprintf(stderr, "Scenario 2: unexpected wlan0 MAC '%s'\n", mac);
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	/* Verify firmware payload, BCF payload, 0xDEAD digital reset snooping & 48MHz HS */
	bool fw_match = true;
	bool bcf_match = true;
	pthread_mutex_lock(&srv.card.lock);
	for (uint32_t i = 0U; i < 40960U; i++) {
		uint8_t exp = (uint8_t)((i * 131U + (i >> 8) * 17U + 0x5AU) & 0xFFU);
		if (srv.card.dmem[i] != exp) {
			fw_match = false;
			break;
		}
	}
	for (uint32_t i = 0U; i < 256U; i++) {
		uint8_t exp = (uint8_t)((i * 37U + 0x11U) & 0xFFU);
		if (srv.card.dmem[(0x80110000U - MM6108_DMEM_BASE) + i] != exp) {
			bcf_match = false;
			break;
		}
	}
	uint32_t dig_resets = srv.card.digital_reset_count;
	uint32_t msi_cnt = srv.card.msi_count;
	uint32_t clk_hz = srv.card.clock_hz;
	bool four_bit = srv.card.four_bit;
	uint32_t irq_before = srv.card.irq_cleared_count;
	pthread_mutex_unlock(&srv.card.lock);

	if (!fw_match || !bcf_match || dig_resets == 0U || msi_cnt == 0U ||
	    !four_bit || clk_hz != 48000000U) {
		fprintf(stderr,
			"Scenario 2 verify failed: fw=%d bcf=%d dig_rst=%u msi=%u 4b=%d clk=%u\n",
			fw_match, bcf_match, dig_resets, msi_cnt, four_bit, clk_hz);
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	/* Inject MM6108 INT1 bit 28 and verify morse_usb_int_handler -> morse_hw_irq_handle clears it */
	server_wake(&srv, 'I');
	bool irq_cleared = false;
	uint64_t deadline = monotonic_ms() + 8000ULL;
	while (monotonic_ms() < deadline) {
		pthread_mutex_lock(&srv.card.lock);
		irq_cleared = (srv.card.irq_cleared_count > irq_before);
		pthread_mutex_unlock(&srv.card.lock);
		if (irq_cleared) {
			break;
		}
		sleep_ms(20U);
	}

	pthread_mutex_lock(&srv.card.lock);
	uint32_t errs = srv.card.proto_sdio_errors;
	uint32_t usb_b = srv.card.proto_usb_bytes;
	pthread_mutex_unlock(&srv.card.lock);

	server_stop(&srv);
	if (!wait_for_path("/sys/class/net/wlan0/address", false, 5000U)) {
		fprintf(stderr, "Scenario 2: wlan0 did not vanish after detach\n");
		unload_morse_module();
		return false;
	}
	if (!unload_morse_module()) {
		return false;
	}

	if (!irq_cleared || errs != 0U) {
		fprintf(stderr, "Scenario 2 IRQ/err check failed: irq_cleared=%d errs=%u\n",
			irq_cleared, errs);
		return false;
	}

	printf("UML TEST: Scenario 2 PASS (48MHz HS, fw=40KiB, dig_rst=%u, irq_cleared=%d, usb=%u)\n",
	       dig_resets, irq_cleared, usb_b);
	return true;
}

static bool run_scenario_3_bus_test_fs_dctrl2(void)
{
	uml_server_t srv;
	printf("UML TEST: Scenario 3 (morse.ko test_mode=5 over USB FS 64B MPS, DCTRL2=true)...\n");
	fflush(stdout);

	if (!load_morse_module("test_mode=5 debug_mask=14")) {
		return false;
	}

	if (!server_start(&srv, true, false, USB_SPEED_FULL_VAL)) {
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	uint64_t deadline = monotonic_ms() + 15000ULL;
	char usb_if[64] = { 0 };
	while (monotonic_ms() < deadline) {
		if (find_dir_entry("/sys/bus/usb/drivers/morse_usb", ":", usb_if, sizeof(usb_if))) {
			break;
		}
		sleep_ms(30U);
	}
	if (usb_if[0] == '\0' || !wait_for_bus_test_done(&srv, 265000U, 15000U)) {
		fprintf(stderr, "Scenario 3: morse_usb did not complete bus_test at Full-Speed\n");
		server_stop(&srv);
		unload_morse_module();
		return false;
	}

	pthread_mutex_lock(&srv.card.lock);
	uint32_t np2 = srv.card.non_pow2_cmd53_seen;
	uint32_t errs = srv.card.proto_sdio_errors;
	uint32_t tx_b = srv.card.proto_tx_bytes;
	uint32_t rx_b = srv.card.proto_rx_bytes;
	pthread_mutex_unlock(&srv.card.lock);

	(void)write_sysfs("/sys/bus/usb/drivers/morse_usb/unbind", usb_if);
	server_stop(&srv);
	if (!unload_morse_module()) {
		return false;
	}

	if (errs != 0U || np2 == 0U || tx_b < 265000U || rx_b < 265000U) {
		fprintf(stderr, "Scenario 3 check failed: errs=%u np2=%u tx=%u rx=%u\n",
			errs, np2, tx_b, rx_b);
		return false;
	}

	printf("UML TEST: Scenario 3 PASS (64B FS MPS, np2_cmd53=%u, tx=%u, rx=%u)\n",
	       np2, tx_b, rx_b);
	return true;
}

int main(void)
{
	mkdir("/proc", 0555);
	mkdir("/sys", 0555);
	mkdir("/dev", 0755);
	mkdir("/tmp", 0777);

	(void)mount("proc", "/proc", "proc", 0U, NULL);
	(void)mount("sysfs", "/sys", "sysfs", 0U, NULL);
	if (mount("devtmpfs", "/dev", "devtmpfs", 0U, NULL) < 0 && errno != EBUSY) {
		perror("mount devtmpfs");
		printf("UML_MORSE_TEST_FAIL: mount devtmpfs failed\n");
		fflush(stdout);
		sync();
		reboot(LINUX_REBOOT_CMD_POWER_OFF);
		return 1;
	}

	if (!wait_for_path("/sys/devices/platform/vhci_hcd.0/attach", true, 5000U)) {
		printf("UML_MORSE_TEST_FAIL: vhci_hcd.0/attach missing\n");
		fflush(stdout);
		sync();
		reboot(LINUX_REBOOT_CMD_POWER_OFF);
		return 1;
	}

	bool ok = run_scenario_1_bus_test_hs_no_dctrl2() &&
		  run_scenario_2_full_probe_fw_irq_wlan() &&
		  run_scenario_3_bus_test_fs_dctrl2();

	if (ok) {
		printf("UML_MORSE_TEST_PASS\n");
	} else {
		printf("UML_MORSE_TEST_FAIL: scenario failure (see stderr/dmesg)\n");
	}
	fflush(stdout);
	fflush(stderr);
	sync();
	reboot(LINUX_REBOOT_CMD_POWER_OFF);
	return ok ? 0 : 1;
}
