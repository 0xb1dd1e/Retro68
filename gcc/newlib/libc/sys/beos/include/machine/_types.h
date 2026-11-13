/* POSIX integer types as BeOS R5 declares them (its <sys/types.h>).

   libroot and libbe were built with these sizes, so code that passes a dev_t, ino_t, off_t or time_t
   to them, or reads a structure they fill in, must use the same ones. newlib's defaults are smaller
   (dev_t 2 bytes, ino_t 2, off_t 4, time_t 8, ...). Each type is replaced through the
   __machine_<type>_defined hook in <sys/_types.h>. Measured with tools/libc_abi_diff.py in the
   BeBox project; see notes/newlib-beos-abi-plan.md there.  */

#ifndef _MACHINE__TYPES_H
#define _MACHINE__TYPES_H

#include <machine/_default_types.h>

#define __machine_dev_t_defined
typedef __int32_t __dev_t;              /* BeOS dev_t: signed 4 bytes */

#define __machine_ino_t_defined
typedef __int64_t __ino_t;              /* signed 8 bytes */

#define __machine_off_t_defined
typedef __int64_t _off_t;               /* off_t is 64 bits; fseeko/lseek take it in a register pair */

#define __machine_fpos_t_defined
typedef __int64_t _fpos_t;              /* must match off_t (see <sys/_types.h>) */

#define __machine_blkcnt_t_defined
typedef __int64_t __blkcnt_t;

#define __machine_uid_t_defined
typedef __uint32_t __uid_t;

#define __machine_gid_t_defined
typedef __uint32_t __gid_t;

#define __machine_nlink_t_defined
typedef __int32_t __nlink_t;            /* signed, unlike newlib's unsigned short */

#define __machine_clock_t_defined
#define _CLOCK_T_ long                  /* BeOS clock_t is signed */

/* time_t is a 32-bit long, as in BeOS (the year 2038 limit comes with that). */
#ifndef _USE_LONG_TIME_T
#define _USE_LONG_TIME_T 1
#endif

/* BeOS struct tm ends with a long tm_gmtoff and a const char *tm_zone (44 bytes, newlib's has 36). */
#define __TM_GMTOFF tm_gmtoff
#define __TM_ZONE tm_zone

/* Limits BeOS R5's <limits.h> reports; <sys/syslimits.h> checks this macro. */
#define __BEOS_LIMITS 1

#endif /* _MACHINE__TYPES_H */
