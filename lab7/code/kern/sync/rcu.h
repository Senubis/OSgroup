#ifndef __KERN_SYNC_RCU_H__
#define __KERN_SYNC_RCU_H__

#include <sem.h>

typedef struct {
    const void *value;
    unsigned epoch;
    unsigned readers[2];
    semaphore_t writer, drained;
    bool waiting;
} rcu_t;

typedef struct {
    const void *value;
    unsigned epoch;
} rcu_read_t;

void rcu_init(rcu_t *rcu, const void *initial);
rcu_read_t rcu_read_lock(rcu_t *rcu);
void rcu_read_unlock(rcu_t *rcu, rcu_read_t read);
// Publish a distinct immutable object. The retired object can be freed on return.
const void *rcu_replace(rcu_t *rcu, const void *replacement);
#ifdef LAB7_RCU_TEST
void rcu_test(void);
#endif

#endif
