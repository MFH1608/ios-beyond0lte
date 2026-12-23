/* SPDX-License-Identifier: MIT */
/*
 * Small BSD-side bridge required by the APFS driver imported from
 * oosexgang/hakios-xnu-kernel (fs/apfs).
 *
 *  - hakios_vm_privileged(): apfs_rw.c uses it in the pageout path to decide
 *    whether the current thread may take the VM reserve (the pageout daemon
 *    and its kin).  It is the same predicate as HakiOS's arch/arm64/kernel/
 *    vm_bsd.c: whether the thread has TH_OPT_VMPRIV.
 *
 *  - thread_runnable_and_run_self(): apfs_vnops.c's lock statistics call this
 *    to split a long wait into blocked/queued/on-CPU time.  HakiOS adds it in
 *    osfmk/kern/thread.c; keeping it here avoids patching the scheduler tree.
 */
#include <stdbool.h>
#include <mach/mach_time.h>
#include <machine/machine_routines.h>
#include <kern/thread.h>

bool hakios_vm_privileged(void);

bool
hakios_vm_privileged(void)
{
	return (current_thread()->options & TH_OPT_VMPRIV) != 0;
}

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
