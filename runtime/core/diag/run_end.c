// The end of a run asked for by the control file (ctl exit, core/base/ctl.c): at the next present, once a capture in
// progress is written.
#include <stdio.h>

#include "cap.h"
#include "host.h"
#include "platform/platform.h"
#include "prof.h"

static int asked;

void run_end_ask(void) { __atomic_store_n(&asked, 1, __ATOMIC_RELEASE); }

void run_end_present(uint64_t frame) {
    if (!__atomic_load_n(&asked, __ATOMIC_ACQUIRE) || cap_busy()) return;
    rt_log("ctl exit, frame %llu: exit", (unsigned long long)frame);
    prof_write();
    fflush(stderr);
    plat_exit(0);
}
