#include <error.h>
#include <stdio.h>
#include <ulib.h>

enum {
    PAGE_SIZE = 4096,
    WORDS_PER_PAGE = PAGE_SIZE / sizeof(int),
    INITIAL_VALUE = 0x12345678,
    CHILD_VALUE = 0x23456789,
    PARENT_VALUE = 0x3456789a,
    CHILD_STATUS = 0x51,
    RECLAIM_ITERATIONS = 32,
};

static volatile unsigned cowtest_page __attribute__((aligned(PAGE_SIZE))) = INITIAL_VALUE;
static const char readonly_marker[] = "COW read-only test";

static void
show_mapping(const char *role)
{
    cprintf("cowtest %s before write: pid=%d data=%p\n",
            role, getpid(), (void *)&cowtest_page);
    print_pgdir();
}

static void
test_isolation_and_wait(void)
{
    int stack_status[3 * WORDS_PER_PAGE] __attribute__((aligned(PAGE_SIZE)));
    // Calls after fork use their own stack frames. Keep the status on a page
    // inside this stack frame that user code does not write after fork.
    int *status = &stack_status[WORDS_PER_PAGE];
    *status = -1;

    int pid = fork();
    if (pid == 0) {
        assert(cowtest_page == INITIAL_VALUE);
        show_mapping("child");
        cowtest_page = CHILD_VALUE;
        assert(cowtest_page == CHILD_VALUE);
        exit(CHILD_STATUS);
    }
    assert(pid > 0);
    assert(cowtest_page == INITIAL_VALUE);
    show_mapping("parent");
    cprintf("cowtest waitpid status slot: %p\n", (void *)status);
    assert(waitpid(pid, status) == 0);
    assert(*status == CHILD_STATUS);
    assert(cowtest_page == INITIAL_VALUE);

    // The child has released its mapping, so the parent can regain write access.
    cowtest_page = PARENT_VALUE;
    assert(cowtest_page == PARENT_VALUE);
    cprintf("cowtest isolation and waitpid pass.\n");
}

static void
test_readonly_page(void)
{
    int pid = fork();
    if (pid == 0) {
        // Force an actual store to this program's own read-only data.
        asm volatile ("sb zero, 0(%0)" : : "r"(readonly_marker) : "memory");
        panic("store to read-only page succeeded\n");
    }
    assert(pid > 0);
    int status = 0;
    assert(waitpid(pid, &status) == 0);
    assert(status == -E_KILLED);
    cprintf("cowtest read-only protection pass.\n");
}

static void
test_repeated_fork(void)
{
    for (int i = 0; i < RECLAIM_ITERATIONS; i++) {
        int pid = fork();
        if (pid == 0) {
            cowtest_page = CHILD_VALUE;
            assert(cowtest_page == CHILD_VALUE);
            exit(CHILD_STATUS);
        }
        assert(pid > 0);
        int status = 0;
        assert(waitpid(pid, &status) == 0);
        assert(status == CHILD_STATUS);
        assert(cowtest_page == PARENT_VALUE);
    }
    assert(wait() == -E_BAD_PROC);
    cprintf("cowtest %d fork/exit cycles pass.\n", RECLAIM_ITERATIONS);
}

int
main(void)
{
    test_isolation_and_wait();
    test_readonly_page();
    test_repeated_fork();
    cprintf("cowtest pass.\n");
    return 0;
}
