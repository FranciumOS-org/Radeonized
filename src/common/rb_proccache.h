/* 3bnd-gi: which processes already carry a user-space patch.
 *
 * A pid is not enough. execve keeps the pid and replaces the address space, and
 * the new image maps the drivers unpatched: a launcher that re-executes itself
 * was skipped for good. The address space (the vm_map) identifies the image. */
#ifndef RB_PROCCACHE_H
#define RB_PROCCACHE_H

#include <stdint.h>

enum {
    RB_PROC_NEW = 0,        /* pid not in the table; *slot = -1 */
    RB_PROC_SEEN = 1,       /* same pid, same image */
    RB_PROC_REEXEC = 2      /* same pid, another image: patch again */
};

static inline int rb_proc_lookup(const int *pids, const uint64_t *maps, int n,
                                 int pid, uint64_t map, int *slot) {
    for (int i = 0; i < n; i++) {
        if (pids[i] != pid) { continue; }
        *slot = i;
        return maps[i] == map ? RB_PROC_SEEN : RB_PROC_REEXEC;
    }
    *slot = -1;
    return RB_PROC_NEW;
}

#endif
