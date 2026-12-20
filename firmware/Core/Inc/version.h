#pragma once

/* Firmware release, independent of the CDC protocol revision. */
#define FW_VERSION_MAJOR 1
#define FW_VERSION_MINOR 0
#define FW_VERSION_PATCH 0

#define FW_STR_IMPL(n) #n
#define FW_STR(n) FW_STR_IMPL(n)
#define FW_VERSION FW_STR(FW_VERSION_MAJOR) "." FW_STR(FW_VERSION_MINOR) "." FW_STR(FW_VERSION_PATCH)

/* USB bcdDevice uses two decimal digits per component (major.minor). */
#if FW_VERSION_MAJOR > 99 || FW_VERSION_MINOR > 99
#error "USB device release requires major and minor in 0..99"
#endif
#define FW_BCD(n) ((((n) / 10) << 4) | ((n) % 10))
