/* Exercise native import calls emitted directly by GCC. */
#include <app/Message.h>
#include <app/Application.h>
#include <support/String.h>
#include <storage/File.h>
#include <stdio.h>

int
main()
{
    BMessage message;
    status_t status = message.AddInt32("direct-import", 7);
    int32 found = -1;
    status_t find_status = message.FindInt32("direct-import", &found);
    status_t point_status = message.AddPoint("direct-point", BPoint(12, 34));
    BString value("resolved");
    status_t string_status = message.AddString("direct-string", value);
    BFile file("/boot/home/retro68-tests/native-import.tmp",
               B_READ_WRITE | B_CREATE_FILE | B_ERASE_FILE);
    bool readable = file.InitCheck() == B_OK && file.IsReadable();
    off_t position = file.Position();
    bool app_present = be_app != NULL;
    printf("native-imports status=%ld find=%ld found=%ld point=%ld string=%ld readable=%d position=%ld app=%d\n",
           (long)status, (long)find_status, (long)found, (long)point_status,
           (long)string_status, readable, (long)position, app_present);
    return status == B_OK && find_status == B_OK && found == 7
           && point_status == B_OK && string_status == B_OK && readable
           && position == 0 ? 0 : 1;
}
