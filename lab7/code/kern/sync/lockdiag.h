#ifndef __KERN_SYNC_LOCKDIAG_H__
#define __KERN_SYNC_LOCKDIAG_H__

#ifdef LAB7_LOCKDIAG
#include <wait.h>

typedef struct {
    const char *name;
    struct proc_struct *owner;
    wait_queue_t waiters;
} lockdiag_mutex_t;

typedef struct {
    const char *name;
    struct proc_struct *owner;
} lockdiag_region_t;

void lockdiag_mutex_init(lockdiag_mutex_t *mutex, const char *name);
bool lockdiag_acquire(lockdiag_mutex_t *mutex);
void lockdiag_release(lockdiag_mutex_t *mutex);
bool lockdiag_region_enter(lockdiag_region_t *region);
void lockdiag_region_leave(lockdiag_region_t *region);
void lockdiag_demo(void);
#endif

#endif
