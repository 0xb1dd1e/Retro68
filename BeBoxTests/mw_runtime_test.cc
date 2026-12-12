/* Host-side tests of the opt-in Metrowerks runtime bridge. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <thread>
#include <vector>
#include <typeinfo>

/* The bridge supplies the strong native BMessage RTTI record. The host
   compiler supplies weak RTTI for this matching single-inheritance root. */
struct BMessage { virtual ~BMessage() {} };
struct MessageChild : BMessage {};
struct MessageSibling : BMessage {};
struct MessageInterface { virtual ~MessageInterface() {} };
struct MessageMultiple : BMessage, MessageInterface {};

__attribute__((noinline)) static MessageChild *child_cast(BMessage *object)
{
    return dynamic_cast<MessageChild *>(object);
}

__attribute__((noinline)) static MessageSibling *sibling_cast(BMessage *object)
{
    return dynamic_cast<MessageSibling *>(object);
}

__attribute__((noinline)) static MessageInterface *secondary_cast(BMessage *object)
{
    return dynamic_cast<MessageInterface *>(object);
}

__attribute__((noinline)) static MessageMultiple *complete_cast(MessageInterface *object)
{
    return dynamic_cast<MessageMultiple *>(object);
}

extern "C" {
void __beos_mw_install_vptr(void *, void *, void *const *, int, int,
    const char *, const char *, int, int, int, void **, int, int, int);
void *__beos_vtable_slot(const void *, int, int, int, void *, int, int);
void *__beos_mw_typeid(const void *, int, void *, int);
int __beos_mw_is_translated(const void *, int);
void *__beos_mw_dynamic_cast_native(const void *, int, const char *);
void *__beos_mw_headof(const void *, int);
}

static int complete_calls, deleting_calls;
static void *expected_object;
static void complete(void *object) { assert(object == expected_object); ++complete_calls; }
static void deleting(void *object) { assert(object == expected_object); ++deleting_calls; }
static void method(void *) {}

static void check_destructor(void *object, void *descriptor)
{
    const int flags[] = {-1, 0, 1, 2, -32768, 65535, 65536, 65537};
    const int deletes[] = {0, 0, 1, 1, 0, 0, 0, 1};
    expected_object = object;
    for (unsigned i = 0; i < sizeof(flags) / sizeof(flags[0]); ++i) {
        complete_calls = deleting_calls = 0;
        void *result = ((void *(*)(void *, int))descriptor)(object, flags[i]);
        assert(result == object);
        assert(complete_calls == !deletes[i]);
        assert(deleting_calls == deletes[i]);
    }
}

static void translated_table()
{
    static int type_token;
    static void *gcc[] = {0, &type_token, (void *)complete, (void *)deleting,
                         (void *)method};
    static void *native[] = {(void *)"NativeBase", 0, 0, 0};
    void **object = 0;
    __beos_mw_install_vptr(&object, gcc + 2, native, 0, 0, "Derived", "Base",
                          0, 0, 0, 0, 0, 0, 3);
    assert(__beos_mw_is_translated(&object, 0));
    assert(__beos_mw_typeid(&object, 0, 0, 1) == &type_token);
    assert(__beos_mw_headof(&object, 0) == &object);
    assert(__beos_vtable_slot(&object, 2, 0, 0, 0, 0, 0) == (void *)method);
    void *dtor = __beos_vtable_slot(&object, 0, 0, 0, 0, 0, 0);
    assert(dtor == __beos_vtable_slot(&object, 1, 0, 0, 0, 0, 0));
    check_destructor(&object, dtor);

    // A second object reuses the translated table without changing it.
    void **other = 0;
    __beos_mw_install_vptr(&other, gcc + 2, native, 0, 0, "Derived", "Base",
                          0, 0, 0, 0, 0, 0, 3);
    assert(other == object);
    check_destructor(&other, dtor);
}

static void secondary_table()
{
    static void *gcc[] = {0, 0, (void *)complete, (void *)deleting,
                         (void *)method, (void *)method, (void *)method};
    static void *secondary[] = {(void *)complete, (void *)deleting, (void *)method};
    static void *native[16] = {};
    alignas(void *) unsigned char object[128] = {};
    __beos_mw_install_vptr(object, gcc + 2, native, 0, 0, "Secondary", "Base",
                          3, 5, 48, secondary, 0, 7, 5);
    void **secondary_vptr;
    memcpy(&secondary_vptr, object + 48, sizeof(secondary_vptr));
    check_destructor(object + 48, secondary_vptr[2]);
    assert(secondary_vptr[3] == (void *)method);
    assert(__beos_vtable_slot(object, 4, 0, 0, 0, 4, 4) == (void *)method);
}

static void message_table()
{
    static void *gcc[] = {0, 0, (void *)complete, (void *)deleting, (void *)method};
    static void *native[4] = {};
    alignas(void *) unsigned char object[32] = {};
    const unsigned what = 0x12345678;
    memcpy(object, &what, sizeof(what));
    __beos_mw_install_vptr(object, gcc + 2, native, 4, 0, "MessageDerived", "BMessage",
                          0, 0, 0, 0, 0, 0, 3);
    unsigned actual;
    memcpy(&actual, object, sizeof(actual));
    assert(actual == what);
    void **table;
    memcpy(&table, object + 4, sizeof(table));
    assert(__beos_mw_is_translated(object, 4));
    assert(__beos_mw_headof(object, 4) == object);
    assert(__beos_vtable_slot(object, 2, 0, 4, 0, 0, 0) == (void *)method);
    check_destructor(object, table[2]);
}

static void native_rtti()
{
    struct Base { const void *type; long offset; };
    struct Type { const char *name; const Base *bases; };
    static const Type base = {"BMessage", 0};
    static const Base bases[] = {{&base, 16}, {0, 0}};
    static const Type child = {"NativeChild", bases};
    static const Type left = {"NativeLeft", 0};
    static const Type right = {"NativeRight", 0};
    static const Base multiple_bases[] = {{&left, 0}, {&right, 24}, {0, 0}};
    static const Type multiple = {"NativeMultiple", multiple_bases};
    static const Type common = {"NativeCommon", 0};
    static const Base left_common_bases[] = {{&common, 0}, {0, 0}};
    static const Base right_common_bases[] = {{&common, 0}, {0, 0}};
    static const Type common_left = {"NativeCommonLeft", left_common_bases};
    static const Type common_right = {"NativeCommonRight", right_common_bases};
    static const Base ambiguous_bases[] = {
        {&common_left, 0}, {&common_right, 24}, {0, 0}};
    static const Type ambiguous = {"NativeAmbiguous", ambiguous_bases};
    // Large prefix values identify a native table in the slot resolver.
    static void *table[] = {0, (void *)0x20000, 0, (void *)&child,
                           (void *)(intptr_t)-16, (void *)method};
    alignas(void *) unsigned char whole[64] = {};
    void *object = whole + 16;
    void **vptr = table + 3;
    memcpy(object, &vptr, sizeof(vptr));
    assert(!__beos_mw_is_translated(object, 0));
    assert(__beos_mw_dynamic_cast_native(object, 0, "NativeChild") == whole);
    assert(__beos_mw_headof(object, 0) == whole);
    assert(__beos_mw_dynamic_cast_native(object, 0, "BMessage") == object);
    assert(__beos_mw_dynamic_cast_native(object, 0, "Missing") == 0);
    assert(__beos_mw_dynamic_cast_native(0, 0, "BMessage") == 0);
    assert(__beos_vtable_slot(object, 0, -1, 0, 0, 0, 0) == (void *)method);
    assert(__beos_vtable_slot(object, 0, -1, 0, (void *)0x1234, 0, 0)
           == (void *)0x1234);

    alignas(void *) unsigned char multiple_object[64] = {};
    static void *multiple_table[] = {
        0, (void *)0x20000, 0, (void *)&multiple,
        (void *)(intptr_t)-24, (void *)method};
    void *secondary = multiple_object + 24;
    void **secondary_vptr = multiple_table + 3;
    memcpy(secondary, &secondary_vptr, sizeof(secondary_vptr));
    assert(__beos_mw_headof(secondary, 0) == multiple_object);
    assert(__beos_mw_dynamic_cast_native(secondary, 0, "NativeMultiple")
           == multiple_object);
    assert(__beos_mw_dynamic_cast_native(secondary, 0, "NativeLeft")
           == multiple_object);
    assert(__beos_mw_dynamic_cast_native(secondary, 0, "NativeRight")
           == secondary);

    static void *ambiguous_table[] = {
        0, (void *)0x20000, 0, (void *)&ambiguous,
        (void *)(intptr_t)-24, (void *)method};
    secondary_vptr = ambiguous_table + 3;
    memcpy(secondary, &secondary_vptr, sizeof(secondary_vptr));
    assert(__beos_mw_dynamic_cast_native(secondary, 0, "NativeCommon") == 0);
}

static void late_and_absent_destructors()
{
    static void *gcc[] = {0, 0, (void *)method, (void *)method,
                         (void *)complete, (void *)deleting, (void *)method};
    static void *native[8] = {};
    void **object = 0;
    __beos_mw_install_vptr(&object, gcc + 2, native, 0, 2, "LateDtor", "Base",
                          0, 0, 0, 0, 0, 0, 5);
    assert(__beos_vtable_slot(&object, 0, 2, 0, 0, 0, 0) == (void *)method);
    assert(__beos_vtable_slot(&object, 4, 2, 0, 0, 0, 0) == (void *)method);
    void *dtor = __beos_vtable_slot(&object, 2, 2, 0, 0, 0, 0);
    assert(dtor == __beos_vtable_slot(&object, 3, 2, 0, 0, 0, 0));
    check_destructor(&object, dtor);

    static void *no_dtor[] = {0, 0, (void *)method};
    __beos_mw_install_vptr(&object, no_dtor + 2, native, 0, -1, "NoDtor", "Base",
                          0, 0, 0, 0, 0, 0, 1);
    assert(__beos_vtable_slot(&object, 0, -1, 0, 0, 0, 0) == (void *)method);
}

static void gcc_table()
{
    static void *table[] = {0, 0, 0, (void *)method};
    void **object = table + 3;
    assert(__beos_vtable_slot(&object, 0, 0, 0, 0, 0, 0) == (void *)method);
}

static void concurrent_construction()
{
    static void *gcc[] = {0, 0, (void *)complete, (void *)deleting, (void *)method};
    static void *native[4] = {};
    std::vector<std::thread> workers;
    for (int i = 0; i < 8; ++i)
        workers.emplace_back([] {
            for (int j = 0; j < 1000; ++j) {
                void **object = 0;
                __beos_mw_install_vptr(&object, gcc + 2, native, 0, 0,
                                      "Threaded", "Base", 0, 0, 0, 0, 0, 0, 3);
                assert(__beos_vtable_slot(&object, 2, 0, 0, 0, 0, 0) == (void *)method);
            }
        });
    for (auto &worker : workers)
        worker.join();
}

static void translated_dynamic_cast()
{
    MessageChild object;
    void **original;
    memcpy(&original, &object, sizeof(original));
    static void *native[4] = {};
    __beos_mw_install_vptr(&object, original, native, 0, 0, "MessageChild",
                          "BMessage", 0, 0, 0, 0, 0, 0, 2);
    assert(child_cast(&object) == &object);
    assert(sibling_cast(&object) == 0);
    assert(__beos_mw_typeid(&object, 0, 0, 1) == &typeid(MessageChild));
    memcpy(static_cast<void *>(&object), &original, sizeof(original));

    MessageMultiple multiple;
    void **multiple_original;
    memcpy(&multiple_original, &multiple, sizeof(multiple_original));
    __beos_mw_install_vptr(&multiple, multiple_original, native, 0, 0,
                          "MessageMultiple", "BMessage", 0, 0, 0, 0, 0, 0, 2);
    MessageInterface *secondary = secondary_cast(&multiple);
    assert(secondary == static_cast<MessageInterface *>(&multiple));
    assert(complete_cast(secondary) == &multiple);
    memcpy(static_cast<void *>(&multiple), &multiple_original,
           sizeof(multiple_original));
}

int main()
{
    translated_table();
    secondary_table();
    message_table();
    native_rtti();
    late_and_absent_destructors();
    gcc_table();
    concurrent_construction();
    translated_dynamic_cast();
    puts("PASS MW runtime tables, signed destructor flags and RTTI");
}
