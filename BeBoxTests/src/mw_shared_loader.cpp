/* Experimental shared-image lifecycle test for the BeOS ABI wrapper. */
#include <kernel/image.h>
#include <stdio.h>

int main()
{
    image_id image = load_add_on("/boot/home/retro68-tests/mw_shared_addon.so");
    if (image < 0) {
        printf("load=%ld\n", (long)image);
        return 1;
    }

    void *address = 0;
    status_t status = get_image_symbol(image, "addon_value",
                                      B_SYMBOL_TYPE_TEXT, &address);
    if (status != B_OK || !address) {
        printf("symbol=%ld\n", (long)status);
        return 2;
    }

    int value = ((int (*)())address)();
    status = unload_add_on(image);
    printf("value=%d unload=%ld\n", value, (long)status);
    return value == 42 && status == B_OK ? 0 : 3;
}
