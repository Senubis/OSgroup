#include <assert.h>
#include <default_sched.h>
#include <proc.h>

//lab6 function3 2413015

#define STRIDE_HALF_RANGE (1U << 31)
#define BIG_STRIDE (1U << 20)

static int
proc_stride_comp_f(void *a, void *b)
{
    uint32_t left = le2proc(a, lab6_run_pool)->lab6_stride;
    uint32_t right = le2proc(b, lab6_run_pool)->lab6_stride;
    uint32_t delta = left - right;

    if (delta == 0)
    {
        return 0;
    }
    // Exactly half a cycle has no shorter direction. Break the tie consistently.
    if (delta == STRIDE_HALF_RANGE)
    {
        return left < right ? -1 : 1;
    }
    return delta > STRIDE_HALF_RANGE ? -1 : 1;
}

static void
stride_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->lab6_run_pool = NULL;
    rq->proc_num = 0;
    rq->max_time_slice = MAX_TIME_SLICE;
}

static void
stride_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL);
    if (proc->time_slice <= 0 || proc->time_slice > rq->max_time_slice)
    {
        proc->time_slice = rq->max_time_slice;
    }

    rq->lab6_run_pool = skew_heap_insert(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, proc_stride_comp_f);
    proc->rq = rq;
    rq->proc_num++;
}

static void
stride_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && rq->proc_num > 0);
    rq->lab6_run_pool = skew_heap_remove(rq->lab6_run_pool,
                                        &proc->lab6_run_pool, proc_stride_comp_f);
    skew_heap_init(&proc->lab6_run_pool);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
stride_pick_next(struct run_queue *rq)
{
    if (rq->lab6_run_pool == NULL)
    {
        return NULL;
    }

    struct proc_struct *proc = le2proc(rq->lab6_run_pool, lab6_run_pool);
    uint32_t priority = proc->lab6_priority == 0 ? 1 : proc->lab6_priority;
    uint32_t pass = BIG_STRIDE / priority;
    // schedule() removes this heap root before the next selection.
    proc->lab6_stride += pass == 0 ? 1 : pass;
    return proc;
}

static void
stride_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    if (proc->time_slice > 0)
    {
        proc->time_slice--;
    }
    if (proc->time_slice == 0)
    {
        proc->need_resched = 1;
    }
}

struct sched_class stride_sched_class = {
    .name = "stride_scheduler",
    .init = stride_init,
    .enqueue = stride_enqueue,
    .dequeue = stride_dequeue,
    .pick_next = stride_pick_next,
    .proc_tick = stride_proc_tick,
};
