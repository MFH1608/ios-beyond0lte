/* SPDX-License-Identifier: MIT */
/*
 * Small BSD-side bridge required by the APFS driver imported from
 * oosexgang/hakios-xnu-kernel (fs/apfs).
 *
 *  - hakios_vm_privileged(): apfs_rw.c uses it in the pageout path to decide
 *    whether the current thread may take the VM reserve (the pageout daemon
 *    and its kin).  It is the same predicate as HakiOS's arch/arm64/kernel/
 *    vm_bsd.c: whether the thread has TH_OPT_VMPRIV.  The BSD build does not
 *    define MACH_KERNEL_PRIVATE, so struct thread is opaque here; use XNU's
 *    exported is_vm_privileged() predicate.
 *
 *  - thread_runnable_and_run_self(): apfs_vnops.c's lock statistics call this
 *    to split a long wait into blocked/queued/on-CPU time.  It reads struct
 *    thread's runnable timer, so it lives in the osfmk build
 *    (osfmk/kern/b2l_apfs_thread.c) where the private thread definition is
 *    visible.
 */
#include <stdbool.h>
#include <kern/thread.h>

bool hakios_vm_privileged(void);

bool
hakios_vm_privileged(void)
{
	return is_vm_privileged() != 0;
}
