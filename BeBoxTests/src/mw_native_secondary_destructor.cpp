/* Exercise the translated Metrowerks secondary destructor slot on BeOS. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern "C" void __beos_mw_install_vptr(void *, void *, void *const *, int,
    int, const char *, const char *, int, int, int, void **, int, int, int);

static int complete_calls, deleting_calls;
static void *expected_object;
static void complete(void *object)
{
    if (object == expected_object) ++complete_calls;
}
static void deleting(void *object)
{
    if (object == expected_object) ++deleting_calls;
}
static void method(void *) {}

int main()
{
    static void *gcc[] = {0, 0, (void *)complete, (void *)deleting,
                         (void *)method, (void *)method, (void *)method};
    static void *secondary[] = {(void *)complete, (void *)deleting,
                                (void *)method};
    static void *native[16] = {};
    alignas(void *) unsigned char object[128] = {};
    __beos_mw_install_vptr(object, gcc + 2, native, 0, 0,
                           "SecondaryDtorProbe", "BNode", 3, 5, 48,
                           secondary, 0, 7, 5);
    void **secondary_vptr;
    memcpy(&secondary_vptr, object + 48, sizeof(secondary_vptr));
    expected_object = object + 48;

    const int flags[] = {-1, 0, 1, 2, -32768, 65535, 65536, 65537};
    const int deleting_expected[] = {0, 0, 1, 1, 0, 0, 0, 1};
    for (unsigned i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i) {
        complete_calls = deleting_calls = 0;
        void *returned = ((void *(*)(void *, int))secondary_vptr[2])
            (expected_object, flags[i]);
        if (returned != expected_object
            || complete_calls != 1 - deleting_expected[i]
            || deleting_calls != deleting_expected[i]) {
            printf("secondary-dtor FAIL flag=%d complete=%d deleting=%d\n",
                   flags[i], complete_calls, deleting_calls);
            return 1;
        }
    }
    puts("secondary-dtor PASS flags=-1,0,1,2,-32768,65535,65536,65537");
    return 0;
}
