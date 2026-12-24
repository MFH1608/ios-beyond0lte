/* SPDX-License-Identifier: MIT */
/*
 * Scheduler-side helper for the APFS driver imported from
 * oosexgang/hakios-xnu-kernel (fs/apfs).
 *
 * apfs_vnops.c's lock statistics call thread_runnable_and_run_self() to split
 * a long wait into blocked/queued/on-CPU time.  The implementation reads
 * struct thread's runnable timer, which is only visible in the osfmk build
 * (MACH_KERNEL_PRIVATE), so it cannot live in bsd/vfs/b2l_apfs_support.c.
 */
#include <kern/thread.h>
#include <mach/mach_time.h>
#include <machine/machine_routines.h>

void thread_runnable_and_run_self(uint64_t *runnable, uint64_t *run);

void
thread_runnable_and_run_self(uint64_t *runnable, uint64_t *run)
{
	thread_t thread = current_thread();
	boolean_t istate = ml_set_interrupts_enabled(FALSE);
	uint64_t now = mach_absolute_time();

	*runnable = thread->runnable_timer.all_bits + (now - thread->runnable_timer.tstamp);
	*run = recount_current_thread_time_mach();
	ml_set_interrupts_enabled(istate);
}
