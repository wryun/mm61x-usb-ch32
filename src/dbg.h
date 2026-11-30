#ifndef DBG_H_
#define DBG_H_

#ifndef DEBUG_UART
#define DEBUG_UART 0
#endif

#if DEBUG_UART
void dbg_puts(const char *s);
void dbg_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#else
static inline void dbg_puts(const char *s)
{
	(void)s;
}
#define dbg_printf(...) do { } while (0)
#endif

#endif /* DBG_H_ */
