/* Cross-image exception test, adapted from memsom's shared-unwinder suite. */
#include <kernel/image.h>
#include <stdio.h>
#include <unistd.h>

typedef void (*throw_fn)(int);
typedef int (*catch_fn)(throw_fn, int);

static void main_throw(int code) { throw code; }
static void *lookup(image_id image, const char *name)
{
    void *pointer = 0;
    return get_image_symbol(image, name, B_SYMBOL_TYPE_TEXT, &pointer) == B_OK
        ? pointer : 0;
}

int main()
{
    image_id image = load_add_on("/boot/home/retro68-tests/mw_exceptions_addon.so");
    if (image < 0) { printf("load=%ld\n", (long)image); return 1; }
    int (*self)(int) = (int (*)(int))lookup(image, "addon_self");
    throw_fn addon_throw = (throw_fn)lookup(image, "addon_throw");
    catch_fn addon_catch = (catch_fn)lookup(image, "addon_catch");
    if (!self || !addon_throw || !addon_catch) { puts("lookup failed"); return 2; }

    int self_result = self(3);
    int reverse = addon_catch(main_throw, 9);
    int forward = 0;
    try { addon_throw(7); }
    catch (...) { forward = 1; }

    printf("exceptions-cross self=%d reverse=%d forward=%d\n",
           self_result, reverse, forward);
    fflush(stdout);
    _exit(self_result == 3 && reverse == 9 && forward == 1 ? 0 : 3);
}
