#include <lockdiag.h>

#ifdef LAB7_LOCKDIAG
#include <assert.h>
#include <kmonitor.h>
#include <proc.h>
#include <sched.h>
#include <stdio.h>
#include <sync.h>

typedef struct {
    wait_t wait;
    lockdiag_mutex_t *target;
    list_entry_t pending_link;
} lockdiag_waiter_t;

static list_entry_t pending = { &pending, &pending };

// Look up the mutex a thread is still blocked on. Interrupts are disabled.
static lockdiag_mutex_t *
waiting_for(struct proc_struct *proc) {
    for (list_entry_t *entry = list_next(&pending); entry != &pending;
         entry = list_next(entry)) {
        lockdiag_waiter_t *waiter = to_struct(entry, lockdiag_waiter_t, pending_link);
        if (waiter->wait.proc == proc) {
            return waiter->target;
        }
    }
    return NULL;
}

// Every previous insertion was checked, so only a cycle through current is new.
static bool
closes_cycle(lockdiag_mutex_t *target) {
    for (lockdiag_mutex_t *edge = target; edge != NULL; edge = waiting_for(edge->owner)) {
        if (edge->owner == current) {
            return 1;
        }
    }
    return 0;
}

static void
report_cycle(lockdiag_mutex_t *target) {
    struct proc_struct *waiter = current;
    cprintf("[lockdiag] deadlock cycle\n");
    do {
        cprintf("[lockdiag] pid=%d waits for %s (owner pid=%d)\n",
                waiter->pid, target->name, target->owner->pid);
        waiter = target->owner;
        if (waiter != current) {
            target = waiting_for(waiter);
        }
    } while (waiter != current);
}

static void
open_monitor(void) {
#ifdef LAB7_LOCKDIAG_MONITOR
    // Fault paths restore the caller's enabled interrupt state first.
    kmonitor(NULL);
#endif
}

void
lockdiag_mutex_init(lockdiag_mutex_t *mutex, const char *name) {
    mutex->name = name;
    mutex->owner = NULL;
    wait_queue_init(&mutex->waiters);
}

// Called from thread context with interrupts enabled on the single-core kernel.
bool
lockdiag_acquire(lockdiag_mutex_t *mutex) {
    bool intr_flag;
    local_intr_save(intr_flag);
    assert(intr_flag && current != NULL);

    if (mutex->owner == NULL) {
        mutex->owner = current;
        local_intr_restore(intr_flag);
        return 1;
    }
    if (mutex->owner == current) {
        cprintf("[lockdiag] reentry pid=%d mutex=%s\n", current->pid, mutex->name);
    } else if (closes_cycle(mutex)) {
        report_cycle(mutex);
    } else {
        lockdiag_waiter_t waiter;
        waiter.target = mutex;
        wait_current_set(&mutex->waiters, &waiter.wait, WT_KSEM);
        list_add_before(&pending, &waiter.pending_link);
        local_intr_restore(intr_flag);
        schedule();
        assert(waiter.wait.wakeup_flags == WT_KSEM && mutex->owner == current);
        return 1;
    }

    local_intr_restore(intr_flag);
    open_monitor();
    return 0;
}

void
lockdiag_release(lockdiag_mutex_t *mutex) {
    bool intr_flag;
    local_intr_save(intr_flag);
    assert(current != NULL && mutex->owner == current);

    wait_t *next = wait_queue_first(&mutex->waiters);
    if (next == NULL) {
        mutex->owner = NULL;
    } else {
        lockdiag_waiter_t *waiter = to_struct(next, lockdiag_waiter_t, wait);
        // Remove the waiting edge and transfer ownership before the thread can run.
        list_del(&waiter->pending_link);
        mutex->owner = next->proc;
        wakeup_wait(&mutex->waiters, next, WT_KSEM, 1);
    }
    local_intr_restore(intr_flag);
}

// Place these probes at the entry and exit of a region intended to be exclusive.
// A rejected entry must skip the region and leave the original owner in place.
bool
lockdiag_region_enter(lockdiag_region_t *region) {
    bool intr_flag;
    local_intr_save(intr_flag);
    assert(intr_flag && current != NULL);

    struct proc_struct *owner = region->owner;
    if (owner == NULL) {
        region->owner = current;
        local_intr_restore(intr_flag);
        return 1;
    }
    cprintf("[lockdiag] %s region=%s pid=%d owner pid=%d\n",
            owner == current ? "reentry" : "mutual exclusion conflict",
            region->name, current->pid, owner->pid);
    local_intr_restore(intr_flag);
    open_monitor();
    return 0;
}

void
lockdiag_region_leave(lockdiag_region_t *region) {
    bool intr_flag;
    local_intr_save(intr_flag);
    assert(current != NULL && region->owner == current);
    region->owner = NULL;
    local_intr_restore(intr_flag);
}
#endif
