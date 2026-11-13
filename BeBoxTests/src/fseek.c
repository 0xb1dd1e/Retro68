/* fseek/ftell/fseeko/ftello on a file, including a position beyond 4 GiB (seek only, nothing is written
   there). off_t is 64 bits in BeOS, so the offset travels in a register pair through newlib to libroot's
   lseek(); a 32-bit off_t cannot do this.
   64-bit values are printed as two halves: newlib's printf is built without %lld on purpose. */
#include <stdio.h>
#include <sys/types.h>

#define HI(x) ((unsigned long)(((unsigned long long)(x)) >> 32))
#define LO(x) ((unsigned long)(((unsigned long long)(x)) & 0xffffffffUL))

int main(void)
{
    const char *path = "/tmp/retro68_fseek.dat";
    FILE *f = fopen(path, "w+");
    int i, c;
    off_t pos;
    if (!f) { puts("fopen failed"); return 1; }
    for (i = 0; i < 100; i++)
        fputc('0' + (i % 10), f);
    fflush(f);

    printf("off_t bytes: %d\n", (int)sizeof(off_t));

    fseek(f, 0, SEEK_END);
    printf("size after write: %ld\n", ftell(f));

    fseek(f, 25, SEEK_SET);
    c = fgetc(f);
    printf("read at 25: %c, tell: %ld\n", c, ftell(f));

    fseek(f, -10, SEEK_END);
    c = fgetc(f);
    printf("read at end-10: %c\n", c);

    fseek(f, 10, SEEK_SET);
    fseek(f, 7, SEEK_CUR);
    c = fgetc(f);
    printf("read at 10+7: %c\n", c);

    /* 4 GiB: needs a 64-bit off_t end to end. Only seek there and read the position back: BeOS does not
       zero-fill the gap when a file is extended past its end (a note in Be's own GNU tools says so), so
       writing at 4 GiB could allocate real disk space, and the BeBox's volumes are about 2 GB. */
    pos = (off_t)1 << 32;
    if (fseeko(f, pos, SEEK_SET) != 0) {
        puts("large seek: failed");
    } else {
        pos = ftello(f);
        printf("large position: hi=%lu lo=%lu\n", HI(pos), LO(pos));
        fseeko(f, 5, SEEK_CUR);
        pos = ftello(f);
        printf("large position + 5: hi=%lu lo=%lu\n", HI(pos), LO(pos));
        fseeko(f, 25, SEEK_SET);
        printf("back to 25: %c\n", fgetc(f));
    }
    fclose(f);
    remove(path);
    return 0;
}
