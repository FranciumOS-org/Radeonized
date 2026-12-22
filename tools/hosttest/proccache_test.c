/* 3bnd-gi: the patched-process table (src/common/rb_proccache.h). */
#include <stdio.h>
#include "../../src/common/rb_proccache.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL proccache: %s\n", what); fails++; }
}

int proccache_tests(void) {
    int pids[3] = {10, 20, 30};
    uint64_t maps[3] = {0xa0, 0xb0, 0xc0};
    int s = 7;
    ck(rb_proc_lookup(pids, maps, 3, 20, 0xb0, &s) == RB_PROC_SEEN && s == 1, "same image is skipped");
    ck(rb_proc_lookup(pids, maps, 3, 20, 0xd0, &s) == RB_PROC_REEXEC && s == 1,
       "same pid with a new address space is patched again, in its own slot");
    ck(rb_proc_lookup(pids, maps, 3, 40, 0xb0, &s) == RB_PROC_NEW && s == -1, "unknown pid is new");
    ck(rb_proc_lookup(pids, maps, 1, 20, 0xb0, &s) == RB_PROC_NEW, "entries past the count are not read");
    ck(rb_proc_lookup(pids, maps, 0, 10, 0xa0, &s) == RB_PROC_NEW, "empty table");
    return fails;
}
