#include <lockdiag.h>

#ifdef LAB7_LOCKDIAG
#include <assert.h>
#include <proc.h>
#include <sem.h>
#include <stdio.h>

static lockdiag_mutex_t mutex_x, mutex_y;
static lockdiag_region_t region = { .name = "demo-region" };
static semaphore_t worker_ready;

static int
hold_x_then_take_y(void *arg) {
    assert(lockdiag_acquire(&mutex_x));
    up(&worker_ready);
    assert(lockdiag_acquire(&mutex_y));
    lockdiag_release(&mutex_y);
    lockdiag_release(&mutex_x);
    return 0;
}

static void
test_mutex_contention(bool close_cycle) {
    lockdiag_mutex_init(&mutex_x, "X");
    lockdiag_mutex_init(&mutex_y, "Y");
    sem_init(&worker_ready, 0);
    assert(lockdiag_acquire(&mutex_y));

    int pid = kernel_thread(hold_x_then_take_y, NULL, 0);
    assert(pid > 0);
    down(&worker_ready);
    // On this kernel, the worker runs through to the blocking acquire after up().
    assert(!wait_queue_empty(&mutex_y.waiters));
    if (close_cycle) {
        assert(!lockdiag_acquire(&mutex_x));
    }
    lockdiag_release(&mutex_y);
    assert(do_wait(pid, NULL) == 0);

    assert(mutex_x.owner == NULL && mutex_y.owner == NULL);
    assert(wait_queue_empty(&mutex_x.waiters) && wait_queue_empty(&mutex_y.waiters));
    assert(lockdiag_acquire(&mutex_y));
    lockdiag_release(&mutex_y);
    cprintf("[lockdiag test] %s: PASS\n",
            close_cycle ? "two-thread cycle and recovery" : "normal contention");
}

static int
enter_owned_region(void *arg) {
    assert(!lockdiag_region_enter(&region));
    return 0;
}

void
lockdiag_demo(void) {
    test_mutex_contention(0);
    test_mutex_contention(1);

    assert(lockdiag_acquire(&mutex_x));
    assert(!lockdiag_acquire(&mutex_x));
    lockdiag_release(&mutex_x);
    assert(lockdiag_region_enter(&region));
    assert(!lockdiag_region_enter(&region));
    assert(region.owner == current);
    cprintf("[lockdiag test] same-thread reentry: PASS\n");

    int pid = kernel_thread(enter_owned_region, NULL, 0);
    assert(pid > 0 && do_wait(pid, NULL) == 0);
    assert(region.owner == current);
    lockdiag_region_leave(&region);
    assert(lockdiag_region_enter(&region));
    lockdiag_region_leave(&region);
    cprintf("[lockdiag test] cross-thread conflict and reuse: PASS\n");
    cprintf("[lockdiag test] all cases: PASS\n");
}
#endif
