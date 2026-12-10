#include <assert.h>
#include <clock.h>
#include <default_sched.h>
#include <proc.h>

#define CFS_BASE_WEIGHT 1024ULL

static int
cfs_compare(void *a, void *b)
{
    struct proc_struct *left = le2proc(a, lab6_run_pool);
    struct proc_struct *right = le2proc(b, lab6_run_pool);
    if (left->cfs_vruntime < right->cfs_vruntime)
    {
        return -1;
    }
    return left->cfs_vruntime > right->cfs_vruntime;
}

static struct proc_struct *
cfs_pick_next(struct run_queue *rq)
{
    if (rq->lab6_run_pool == NULL)
    {
        return NULL;
    }
    return le2proc(rq->lab6_run_pool, lab6_run_pool);
}

static void
cfs_init(struct run_queue *rq)
{
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    rq->cfs_min_vruntime = 0;
}

static void
cfs_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL);
    if (proc->cfs_vruntime < rq->cfs_min_vruntime)
    {
        proc->cfs_vruntime = rq->cfs_min_vruntime;
    }
    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, cfs_compare);
    proc->rq = rq;
    rq->proc_num++;
}

static void
cfs_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0);
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, cfs_compare);
    skew_heap_init(&proc->lab6_run_pool);
    proc->rq = NULL;
    rq->proc_num--;
    proc->cfs_exec_start = clock_read_time();
}

static uint64_t
cfs_weighted_time(uint64_t elapsed, struct proc_struct *proc)
{
    uint32_t weight = proc->lab6_priority;
    assert(weight > 0);
    // Split the quotient and remainder before multiplying by the base weight.
    uint64_t weighted = elapsed / weight * CFS_BASE_WEIGHT +
                        elapsed % weight * CFS_BASE_WEIGHT / weight;
    if (weighted == 0 && elapsed != 0)
    {
        return 1;
    }
    return weighted;
}

static void
cfs_account(struct run_queue *rq, struct proc_struct *proc)
{
    uint64_t now = clock_read_time();
    proc->cfs_vruntime += cfs_weighted_time(now - proc->cfs_exec_start, proc);
    proc->cfs_exec_start = now;

    struct proc_struct *next = cfs_pick_next(rq);
    uint64_t min_vruntime = proc->cfs_vruntime;
    if (next != NULL && next->cfs_vruntime < min_vruntime)
    {
        min_vruntime = next->cfs_vruntime;
    }
    if (min_vruntime > rq->cfs_min_vruntime)
    {
        rq->cfs_min_vruntime = min_vruntime;
    }
}

static void
cfs_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    cfs_account(rq, proc);
    struct proc_struct *next = cfs_pick_next(rq);
    // Use one timer interval, normalized to the current process's weight.
    uint64_t granularity = cfs_weighted_time(CLOCK_TICK_INTERVAL, proc);
    if (next != NULL && proc->cfs_vruntime > next->cfs_vruntime &&
        proc->cfs_vruntime - next->cfs_vruntime >= granularity)
    {
        proc->need_resched = 1;
    }
}

struct sched_class cfs_sched_class = {
    .name = "cfs_scheduler",
    .init = cfs_init,
    .enqueue = cfs_enqueue,
    .dequeue = cfs_dequeue,
    .pick_next = cfs_pick_next,
    .proc_tick = cfs_proc_tick,
    .put_prev = cfs_account,
};
