/* Check native storage-class secondary offsets and cross-casts on R5. */
#include <storage/File.h>
#include <storage/Directory.h>
#include <stdio.h>

int main()
{
    BFile file("/boot/home/retro68-tests/native-rtti.tmp",
               B_READ_WRITE | B_CREATE_FILE);
    BPositionIO *io = &file;
    BNode *file_node = dynamic_cast<BNode *>(io);
    BFile *file_whole = dynamic_cast<BFile *>(io);
    long file_offset = (long)((char *)io - (char *)&file);

    BDirectory directory("/boot/home");
    BEntryList *list = &directory;
    BNode *dir_node = dynamic_cast<BNode *>(list);
    BDirectory *dir_whole = dynamic_cast<BDirectory *>(list);
    long dir_offset = (long)((char *)list - (char *)&directory);

    printf("native-metadata file=%ld/%d/%d directory=%ld/%d/%d init=%ld\n",
           file_offset, file_node == static_cast<BNode *>(&file),
           file_whole == &file, dir_offset,
           dir_node == static_cast<BNode *>(&directory),
           dir_whole == &directory, (long)directory.InitCheck());
    return file_offset == 48 && dir_offset == 48
        && file_node == static_cast<BNode *>(&file) && file_whole == &file
        && dir_node == static_cast<BNode *>(&directory)
        && dir_whole == &directory && directory.InitCheck() == B_OK ? 0 : 1;
}
