/* Diagnostic for loading the opt-in shared unwinder without C++ exceptions. */
#include <kernel/image.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void trace(const char *text)
{
    int fd = open("/boot/home/unwind-load.trace", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { write(fd, text, strlen(text)); close(fd); }
}

int main()
{
    trace("before load\n");
    image_id image = load_add_on("/boot/home/config/lib/libunwind.so");
    trace("after load\n");
    printf("unwind image=%ld\n", (long)image);
    return image < 0 ? 1 : 0;
}
