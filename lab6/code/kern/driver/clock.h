#ifndef __KERN_DRIVER_CLOCK_H__
#define __KERN_DRIVER_CLOCK_H__

#include <defs.h>

#define CLOCK_TICK_INTERVAL 100000ULL

extern volatile size_t ticks;

uint64_t clock_read_time(void);
void clock_init(void);
void clock_set_next_event(void);

#endif /* !__KERN_DRIVER_CLOCK_H__ */
