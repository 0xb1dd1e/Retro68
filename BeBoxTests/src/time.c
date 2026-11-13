/* time(), gettimeofday() and gmtime(). The clock of the machine may be wrong, so nothing here depends on the
   date: the two clocks must agree, time_t is 4 bytes as in BeOS, and a broken-down time must be sane. */
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

int main(void)
{
    time_t t1, t2, back;
    struct timeval tv;
    struct tm *g, copy;
    char buf[32];

    printf("time_t bytes: %d\n", (int)sizeof(time_t));
    t1 = time(NULL);
    if (gettimeofday(&tv, NULL) != 0) { puts("gettimeofday failed"); return 1; }
    t2 = time(NULL);
    printf("clocks agree: %s\n", (tv.tv_sec >= t1 && tv.tv_sec <= t2 + 1) ? "ok" : "BAD");
    printf("microseconds in range: %s\n", (tv.tv_usec >= 0 && tv.tv_usec < 1000000) ? "ok" : "BAD");
    printf("time is monotonic: %s\n", (t2 >= t1) ? "ok" : "BAD");

    g = gmtime(&t1);
    if (!g) { puts("gmtime failed"); return 1; }
    copy = *g;
    printf("fields sane: %s\n", (copy.tm_year >= 70 && copy.tm_mon >= 0 && copy.tm_mon < 12 &&
                                 copy.tm_mday >= 1 && copy.tm_mday <= 31 && copy.tm_hour < 24 &&
                                 copy.tm_min < 60 && copy.tm_sec < 62) ? "ok" : "BAD");
    strftime(buf, sizeof buf, "%Y", &copy);
    printf("year has 4 digits: %s\n", (strlen(buf) == 4) ? "ok" : "BAD");
    back = mktime(&copy);                       /* the local zone defaults to UTC */
    printf("mktime round trip: %s\n", (back == t1) ? "ok" : "BAD");
    return 0;
}
