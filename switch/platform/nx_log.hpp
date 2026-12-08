#ifndef JFGNX_NX_LOG_H
#define JFGNX_NX_LOG_H

#include <stdarg.h>

// Horizon app folder. libnx mounts sdmc at "/", so both spellings work;
// prefer the sdmc: form from the port plan, then the unix mount.
#define JFGNX_APP_DIR_SDMC "sdmc:/switch/jetforcegemini-nx"
#define JFGNX_APP_DIR_UNIX "/switch/jetforcegemini-nx"
#define JFGNX_LOG_NAME "jetforcegemini.log"
#define JFGNX_PREV_LOG_NAME "jetforcegemini.prev.log"

#ifdef __cplusplus
extern "C" {
#endif

// stdout (nxlink when connected) plus the SD log file. Always appends a newline
// and flushes; unbuffered so a crash still leaves the last line on disk.
void nx_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void nx_logv(const char *fmt, va_list ap);
void nx_log_flush(void);

// Called from platform_init after create_directories: opens the SD log if
// userAppInit could not (mkdir/fopen failed that early).
void nx_log_ensure_file(void);

int nx_log_nxlink_connected(void);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
#include <atomic>
#include <cstdint>

// First hit and every 60th after that. Writes the 1-based count to *n_out.
inline bool nx_log_nth(std::atomic<uint32_t> &counter, uint32_t *n_out = nullptr) {
    const uint32_t n = counter.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n_out != nullptr) {
        *n_out = n;
    }
    return n == 1 || (n % 60) == 0;
}
#endif

#endif
