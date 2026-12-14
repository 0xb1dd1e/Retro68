/* Coverage for generated C, scoped data, network and Media Kit imports. */
#ifdef SOCKET_FIRST
#include <net/socket.h>
#endif
#include <sys/select.h>
#include <sys/uio.h>
#include <stdio.h>
#include <net/socket.h>
#include <Application.h>
#include <MediaDefs.h>
#include <MediaRoster.h>

static_assert(sizeof(fd_set) == 32, "R5 uses a 256-descriptor bitmap");

int main()
{
    fd_set descriptors;
    FD_ZERO(&descriptors);
    FD_SET(255, &descriptors);
    bool bitmap = FD_ISSET(255, &descriptors);
    FD_CLR(255, &descriptors);
    bitmap = bitmap && !FD_ISSET(255, &descriptors);

    char byte = 0;
    iovec vector = { &byte, 1 };
    bool c_import = readv(-1, &vector, 1) == -1;
    int descriptor = socket(AF_INET, SOCK_DGRAM, 0);
    bool network = descriptor >= 0;
    if (descriptor >= 0) network = closesocket(descriptor) == 0;

    BApplication app("application/x-vnd.retro68-sdk-import-test");
    status_t status = B_ERROR;
    BMediaRoster *roster = BMediaRoster::Roster(&status);
    bool data = media_source::null.port == -1 && media_source::null.id == -1;
    printf("sdk-imports bitmap=%d readv=%d network=%d data=%d roster=%d status=%ld\n",
           bitmap, c_import, network, data, roster != NULL, (long)status);
    return bitmap && c_import && network && data && roster && status == B_OK ? 0 : 1;
}
