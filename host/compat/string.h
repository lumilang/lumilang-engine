/* strlcpy and strlcat for a host libc that lacks them (glibc before 2.38: Debian 12). The engine's parts call them, as
 * the chip's newlib provides them. host/harness.py puts this directory on the include path only when its build-time
 * probe finds the libc without them (ENGINE_INCS), so no chip image and no libc that has them sees this file.
 * @req CI-68 */
#pragma once
#include_next <string.h>

#include <stddef.h>

static inline size_t lumilang_host_strlcpy(char *to, const char *from, size_t capacity)
{
    size_t length = strlen(from);
    if (capacity) {
        size_t kept = length < capacity - 1 ? length : capacity - 1;
        memcpy(to, from, kept);
        to[kept] = '\0';
    }
    return length;
}

static inline size_t lumilang_host_strlcat(char *to, const char *from, size_t capacity)
{
    size_t held = strnlen(to, capacity);
    return held == capacity ? capacity + strlen(from) : held + lumilang_host_strlcpy(to + held, from, capacity - held);
}

/* Macros, so a libc that has the functions (the unit test builds with this directory on any libc) never meets a second declaration. */
#define strlcpy lumilang_host_strlcpy
#define strlcat lumilang_host_strlcat
