#ifdef LAB7_RCU_TEST
#include <rcu.h>
#include <proc.h>
#include <kmalloc.h>
#include <assert.h>
#include <stdio.h>

static rcu_t domain;
static int *old_value;
static int new_value = 2;
static semaphore_t reclaimed;

static int replace_value(void *unused) {
    assert(rcu_replace(&domain, &new_value) == old_value);
    kfree(old_value);
    up(&reclaimed);
    return 0;
}

void rcu_test(void) {
    old_value = kmalloc(sizeof(*old_value));
    assert(old_value != NULL);
    *old_value = 1;
    rcu_init(&domain, old_value);
    sem_init(&reclaimed, 0);
    rcu_read_t first = rcu_read_lock(&domain);
    rcu_read_t second = rcu_read_lock(&domain);
    int pid = kernel_thread(replace_value, NULL, 0);
    assert(pid > 0);

    rcu_read_t later;
    for (;;) {
        later = rcu_read_lock(&domain);
        if (later.value == &new_value) break;
        rcu_read_unlock(&domain, later);
        do_sleep(1);
    }
    assert(*(const int *)later.value == 2);
    assert(!try_down(&reclaimed));
    rcu_read_unlock(&domain, first);
    do_sleep(1);
    assert(!try_down(&reclaimed));
    assert(*(const int *)second.value == 1);
    rcu_read_unlock(&domain, second);
    down(&reclaimed);
    assert(do_wait(pid, NULL) == 0);
    rcu_read_unlock(&domain, later);
    // No readers: the next publication can reuse the first epoch immediately.
    assert(rcu_replace(&domain, NULL) == &new_value);
    cprintf("[RCU] old readers, late reader, reclamation and epoch reuse: PASS\n");
}
#endif
