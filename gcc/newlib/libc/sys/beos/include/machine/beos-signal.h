/* Public BeOS R5 signal ABI declarations for the powerpc-be-beos newlib port.
   Values and structure member order are based on the public R5 POSIX
   signal.h interface.  Native implementations are imported from libroot.so. */

#ifndef _MACHINE_BEOS_SIGNAL_H
#define _MACHINE_BEOS_SIGNAL_H

#include <stddef.h>
#include <sys/types.h>

#ifndef _SIGSET_T_DECLARED
#define _SIGSET_T_DECLARED
typedef long sigset_t;
#endif

typedef void (*_sig_func_ptr)(int);
typedef _sig_func_ptr __signal_func_ptr;

#define SIG_DFL ((_sig_func_ptr)0)
#define SIG_IGN ((_sig_func_ptr)1)
#define SIG_ERR ((_sig_func_ptr)-1)

#define SIGHUP       1
#define SIGINT       2
#define SIGQUIT      3
#define SIGILL       4
#define SIGCHLD      5
#define SIGABRT      6
#define SIGPIPE      7
#define SIGFPE       8
#define SIGKILL      9
#define SIGSTOP     10
#define SIGSEGV     11
#define SIGCONT     12
#define SIGTSTP     13
#define SIGALRM     14
#define SIGTERM     15
#define SIGTTIN     16
#define SIGTTOU     17
#define SIGUSR1     18
#define SIGUSR2     19
#define SIGWINCH    20
#define SIGKILLTHR  21
#define SIGTRAP     22
#define SIGBUS SIGSEGV
#define NSIG 23

#define SIG_BLOCK    1
#define SIG_UNBLOCK  2
#define SIG_SETMASK  3

#define SA_NOCLDSTOP 1

/* BeOS R5 orders these fields as handler, mask, flags, and userdata. */
struct sigaction {
    _sig_func_ptr sa_handler;
    sigset_t sa_mask;
    int sa_flags;
    void *sa_userdata;
};

/* BeOS R5 orders stack_t as pointer, size, then flags. */
typedef struct stack_t {
    void *ss_sp;
    size_t ss_size;
    int ss_flags;
} stack_t;

_sig_func_ptr signal(int signal_number, _sig_func_ptr handler);
int raise(int signal_number);
int sigaction(int signal_number, const struct sigaction *action, struct sigaction *old_action);
int sigemptyset(sigset_t *set);
int sigfillset(sigset_t *set);
int sigaddset(sigset_t *set, int signal_number);
int sigdelset(sigset_t *set, int signal_number);
int sigismember(const sigset_t *set, int signal_number);
int sigprocmask(int how, const sigset_t *set, sigset_t *old_set);
int sigpending(sigset_t *set);
int sigsuspend(const sigset_t *set);
int sigaltstack(const stack_t *stack, stack_t *old_stack);
int kill(pid_t process, int signal_number);
const char *strsignal(int signal_number);
extern const char * const sys_siglist[NSIG];

#endif /* _MACHINE_BEOS_SIGNAL_H */
