#include <stdio.h>
#include <ulib.h>

int zero;

int
main(void) {
    int result;
    /* Exercise the RV64 instruction, including its defined divide-by-zero result. */
    asm volatile ("divw %0, %1, %2" : "=r"(result) : "r"(1), "r"(zero));
    cprintf("value is %d.\n", result);
    panic("FAIL: T.T\n");
}

