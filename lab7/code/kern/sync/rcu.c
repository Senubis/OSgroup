#include <rcu.h>
#include <sync.h>

void rcu_init(rcu_t *rcu, const void *initial) {
    rcu->value = initial;
    rcu->epoch = 0;
    rcu->readers[0] = rcu->readers[1] = 0;
    rcu->waiting = 0;
    sem_init(&rcu->writer, 1);
    sem_init(&rcu->drained, 0);
}

rcu_read_t rcu_read_lock(rcu_t *rcu) {
    bool intr;
    local_intr_save(intr);
    rcu_read_t read = {rcu->value, rcu->epoch};
    rcu->readers[read.epoch]++;
    local_intr_restore(intr);
    return read;
}

void rcu_read_unlock(rcu_t *rcu, rcu_read_t read) {
    bool intr;
    local_intr_save(intr);
    assert(rcu->readers[read.epoch] > 0);
    if (--rcu->readers[read.epoch] == 0 && read.epoch != rcu->epoch && rcu->waiting) {
        up(&rcu->drained);
    }
    local_intr_restore(intr);
}

const void *rcu_replace(rcu_t *rcu, const void *replacement) {
    bool intr;
    down(&rcu->writer);
    local_intr_save(intr);
    const void *retired = rcu->value;
    unsigned old_epoch = rcu->epoch;
    rcu->value = replacement;
    rcu->epoch ^= 1;
    bool wait = rcu->waiting = rcu->readers[old_epoch] != 0;
    local_intr_restore(intr);
    if (wait) {
        down(&rcu->drained);
    }
    rcu->waiting = 0;
    up(&rcu->writer);
    return retired;
}
