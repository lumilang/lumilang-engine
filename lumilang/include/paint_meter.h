#pragma once
/* @req MEA-20 Lab-only instruction counters of the paint's row work: every macro is empty unless CONFIG_PAINT_METER, which only tools/psramtrace/bench.sdkconfig sets (pixelbench.py check holds it so). */
#include <stdint.h>

#if defined(__has_include)
#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif
#endif

enum {
    PAINT_METER_ROWS_MADE, PAINT_METER_ROWS_MADE_CALLS, PAINT_METER_MIX_SCALAR, PAINT_METER_MIX_SCALAR_CALLS, PAINT_METER_MIX_SCALAR_PIXELS,
    PAINT_METER_KERNEL_BODY, PAINT_METER_KERNEL_HEAD_TAIL, PAINT_METER_KERNEL_SETUP, PAINT_METER_KERNEL_CALLS, PAINT_METER_KERNEL_PIXELS,
    PAINT_METER_KERNEL_GROUPS, PAINT_METER_PLACE_ROW,
    PAINT_METER_SLOTS = 32
};

#if defined(CONFIG_PAINT_METER)
#if !defined(__XTENSA__)
#error "CONFIG_PAINT_METER counts with the Xtensa ICOUNT register: esp32s3 under QEMU only"
#endif
extern uint32_t paint_meter[PAINT_METER_SLOTS];   /* defined by the bench, which prints it per window */
static inline uint32_t paint_meter_now(void)
{
    uint32_t value;
    __asm__ volatile("rsr.icount %0" : "=a"(value));
    return value;
}
#define PAINT_METER_START(name) const uint32_t name = paint_meter_now()
#define PAINT_METER_STOP(name, slot) (paint_meter[slot] += paint_meter_now() - (name))
#define PAINT_METER_ADD(slot, amount) (paint_meter[slot] += (uint32_t) (amount))
#else
#define PAINT_METER_START(name) ((void) 0)
#define PAINT_METER_STOP(name, slot) ((void) 0)
#define PAINT_METER_ADD(slot, amount) ((void) 0)
#endif
