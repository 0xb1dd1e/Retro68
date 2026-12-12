/* Virtual slot lookup adapted from memsom/beos-powerpc-compiler,
   a5ba158db15b73e5fc1ffeb417ba431e74f59cac, runtime/beos-crt0.s.
   C callers and return values use the existing AIX function descriptors.  */

#include <stdint.h>
#include <string.h>

void *
__beos_vtable_slot (const void *object, int index, int dtor_index,
                    int vptr_offset, void *direct, int group_at,
                    int group_shift)
{
    void *const *table;
    memcpy(&table, (const char *)object + vptr_offset, sizeof(table));
    int translated = (uintptr_t) table[-3] == 0x4d575654;
    intptr_t prefix = (intptr_t) table[-2];

    /* A native MW prefix is a pointer, while an Itanium offset-to-top
       is a small signed integer. Translated tables carry a signature. */
    if (!translated && prefix >= -65536 && prefix <= 65536)
        return table[index];
    if (!translated && group_at == 0 && direct != 0)
        return direct;

    if (group_at != 0 && index >= group_at)
        index += group_shift;
    else if (dtor_index >= 0 && index >= dtor_index)
        index = index <= dtor_index + 1 ? dtor_index : index - 1;
    return table[index + 2];
}
