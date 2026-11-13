/* The sizes and signedness of the POSIX types, as BeOS R5's <sys/types.h> defines them.
   libroot and libbe were built with those, so code that passes dev_t, ino_t, off_t or time_t to them must
   agree; see notes/newlib-beos-abi-plan.md in the BeBox project. */
#include <stdio.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/timeb.h>
#include <time.h>
#include <utime.h>

#define SHOW(t) printf("%-10s %d %s\n", #t, (int)sizeof(t), ((t)-1 < 0) ? "signed" : "unsigned")

int main(void)
{
    SHOW(dev_t);
    SHOW(ino_t);
    SHOW(off_t);
    SHOW(mode_t);
    SHOW(nlink_t);
    SHOW(uid_t);
    SHOW(gid_t);
    SHOW(time_t);
    SHOW(clock_t);
    SHOW(blkcnt_t);
    SHOW(blksize_t);
    printf("struct timeval %d\n", (int)sizeof(struct timeval));
    printf("struct timeb %d\n", (int)sizeof(struct timeb));
    printf("struct utimbuf %d\n", (int)sizeof(struct utimbuf));
    return 0;
}
