/* Emulator coverage for native Metrowerks secondary-base RTTI. */
#include <storage/File.h>
#include <storage/Node.h>
#include <support/DataIO.h>
#include <stdio.h>

int main()
{
    BFile file("/boot/home/retro68-tests/native-rtti.tmp",
               B_READ_WRITE | B_CREATE_FILE | B_ERASE_FILE);
    if (file.InitCheck() != B_OK) {
        printf("BFile init=%ld\n", (long)file.InitCheck());
        return 1;
    }

    BPositionIO *position = &file;
    BNode *node = dynamic_cast<BNode *>(position);
    BStatable *statable = dynamic_cast<BStatable *>(position);
    BFile *complete = dynamic_cast<BFile *>(position);
    BPositionIO *position_again = dynamic_cast<BPositionIO *>(
        static_cast<BNode *>(&file));
    void *whole = dynamic_cast<void *>(position);

    bool passed = node == static_cast<BNode *>(&file)
        && statable == static_cast<BStatable *>(&file)
        && complete == &file
        && position_again == position
        && whole == &file;
    printf("native-secondary-rtti node=%d statable=%d file=%d sibling=%d "
           "void=%d\n", node == static_cast<BNode *>(&file),
           statable == static_cast<BStatable *>(&file), complete == &file,
           position_again == position, whole == &file);
    return passed ? 0 : 2;
}
