#include <assert.h>
#include <clock.h>
#include <proc.h>
#include <sched.h>
#include <stdio.h>
#include <sync.h>

#define BENCH_TASK_COUNT 3

struct bench_order
{
    int count;
    char ids[BENCH_TASK_COUNT];
};

struct bench_task
{
    char id;
    uint64_t burst;
    uint64_t enqueued_at;
    uint64_t started_at;
    uint64_t finished_at;
    struct bench_order *order;
};

static int
bench_worker(void *arg)
{
    struct bench_task *task = arg;
    int runs = current->runs;
    assert(task->order->count < BENCH_TASK_COUNT);
    task->order->ids[task->order->count++] = task->id;

    task->started_at = clock_read_time();
    uint64_t finished;
    do
    {
        finished = clock_read_time();
    } while (finished - task->started_at < task->burst);
    task->finished_at = finished;

    assert(current->runs == runs && !current->need_resched);
    return 0;
}

static void
bench_workload(const char *name, const uint64_t bursts[BENCH_TASK_COUNT])
{
    struct bench_order order = {0};
    struct bench_task tasks[BENCH_TASK_COUNT];
    int pids[BENCH_TASK_COUNT];
    int created;

    // Keep the parent behind measured jobs if an early exit wakes do_wait().
    uint64_t parent_estimate = current->sjf_burst_estimate;
    current->sjf_burst_estimate = ~(uint64_t)0;

    bool intr_flag;
    local_intr_save(intr_flag);
    for (created = 0; created < BENCH_TASK_COUNT; created++)
    {
        struct bench_task *task = &tasks[created];
        *task = (struct bench_task) {
            .id = 'A' + created,
            .burst = bursts[created],
            .order = &order,
        };
        int pid = kernel_thread(bench_worker, task, 0);
        pids[created] = pid;
        if (pid < 0)
        {
            break;
        }
        task->enqueued_at = clock_read_time();
        struct proc_struct *proc = find_proc(pid);
        assert(proc != NULL && proc->parent == current);
        proc->sjf_burst_estimate = task->burst;
    }
    local_intr_restore(intr_flag);

    for (int i = 0; i < created; i++)
    {
        int ret = do_wait(pids[i], NULL);
        assert(ret == 0);
    }
    current->sjf_burst_estimate = parent_estimate;
    if (created != BENCH_TASK_COUNT)
    {
        panic("sched_bench: kernel_thread failed: %e", pids[created]);
    }

    assert(order.count == BENCH_TASK_COUNT);
    uint64_t total_wait = 0, total_turnaround = 0;
    for (int i = 0; i < BENCH_TASK_COUNT; i++)
    {
        const struct bench_task *task = &tasks[i];
        assert(task->started_at >= task->enqueued_at);
        assert(task->finished_at - task->started_at >= task->burst);
        total_wait += task->started_at - task->enqueued_at;
        total_turnaround += task->finished_at - task->enqueued_at;
    }

    cprintf("[sched_bench] %s order=%c,%c,%c avg_wait_ticks=%llu avg_turnaround_ticks=%llu\n",
            name, order.ids[0], order.ids[1], order.ids[2],
            (unsigned long long)(total_wait / BENCH_TASK_COUNT),
            (unsigned long long)(total_turnaround / BENCH_TASK_COUNT));
}

void
sched_bench_run(void)
{
    static const uint64_t long_first[BENCH_TASK_COUNT] = {
        12 * CLOCK_TICK_INTERVAL, 2 * CLOCK_TICK_INTERVAL, 4 * CLOCK_TICK_INTERVAL,
    };
    static const uint64_t equal[BENCH_TASK_COUNT] = {
        4 * CLOCK_TICK_INTERVAL, 4 * CLOCK_TICK_INTERVAL, 4 * CLOCK_TICK_INTERVAL,
    };

    bench_workload("long-first", long_first);
    bench_workload("equal", equal);
    cprintf("[sched_bench] PASS\n");
}
