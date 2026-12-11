#include <assert.h>
#include <clock.h>
#include <default_sched.h>
#include <proc.h>

static void
basic_init(struct run_queue *rq)
{
    list_init(&rq->run_list);
    rq->proc_num = 0;
}

static void
basic_enqueue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == NULL && list_empty(&proc->run_link));
    list_add_before(&rq->run_list, &proc->run_link);
    proc->rq = rq;
    rq->proc_num++;
}

static void
basic_dequeue(struct run_queue *rq, struct proc_struct *proc)
{
    assert(proc->rq == rq && !list_empty(&proc->run_link) && rq->proc_num > 0);
    list_del_init(&proc->run_link);
    proc->rq = NULL;
    rq->proc_num--;
}

static struct proc_struct *
fifo_pick_next(struct run_queue *rq)
{
    if (list_empty(&rq->run_list))
    {
        return NULL;
    }
    return le2proc(list_next(&rq->run_list), run_link);
}

static struct proc_struct *
sjf_pick_next(struct run_queue *rq)
{
    struct proc_struct *best = NULL;
    uint64_t best_burst = 0;
    list_entry_t *head = &rq->run_list;
    for (list_entry_t *entry = list_next(head); entry != head; entry = list_next(entry))
    {
        struct proc_struct *proc = le2proc(entry, run_link);
        uint64_t burst = proc->sjf_burst_estimate;
        if (burst == 0)
        {
            burst = CLOCK_TICK_INTERVAL;
        }
        // Keep the earlier arrival when two estimates are equal.
        if (best == NULL || burst < best_burst)
        {
            best = proc;
            best_burst = burst;
        }
    }
    return best;
}

static void
basic_proc_tick(struct run_queue *rq, struct proc_struct *proc)
{
    // The running process keeps the CPU until it blocks, exits, or yields.
}

struct sched_class fifo_sched_class = {
    .name = "fifo_scheduler",
    .init = basic_init,
    .enqueue = basic_enqueue,
    .dequeue = basic_dequeue,
    .pick_next = fifo_pick_next,
    .proc_tick = basic_proc_tick,
};

struct sched_class sjf_sched_class = {
    .name = "sjf_scheduler",
    .init = basic_init,
    .enqueue = basic_enqueue,
    .dequeue = basic_dequeue,
    .pick_next = sjf_pick_next,
    .proc_tick = basic_proc_tick,
};
