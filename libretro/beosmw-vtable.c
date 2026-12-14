/* Adapted from memson/beos-powerpc-compiler, commit
   a5ba158db15b73e5fc1ffeb417ba431e74f59cac, runtime/beos-vtable.c. */

/* Metrowerks vtables for GCC subclasses.
 *
 * GCC stores an Itanium vptr in the constructor.  For a class derived
 * from a Metrowerks Be class, translate that table once per Itanium
 * vtable into the Metrowerks layout and install the new vptr:
 *
 *     [-3 "MWVT"][-2 whole offset][-1 Itanium type_info]
 *     [type_info *][offset][slot 0][slot 1]...
 *                           ^ vptr
 *
 * The words before the vptr form a valid Itanium prefix, so GCC's
 * typeid/dynamic_cast can read them.  __beos_vtable_slot recognises the
 * translated table by the signature word.  The translation is per GCC
 * vtable, so it covers overridden methods, newly declared virtuals and
 * the deleting destructor without any compile-time slot data.
 *
 * This lives in its own object because both executables (beos-start.o)
 * and shared libraries need it; beos-start.o also defines `_start` and
 * therefore cannot be linked into a library.
 */

#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#define MW_VT_WORDS 120

struct mw_base_info
{
	void *type;			/* Metrowerks type_info pointer */
	long offset;
};

struct mw_type_info
{
	const char *name;
	const struct mw_base_info *bases;
};

#define MW_VT_SIGNATURE 0x4d575654	/* "MWVT" */

struct mw_vtable_entry
{
	void *key;			/* the GCC Itanium vtable */
	struct mw_type_info type_info;
	struct mw_base_info bases[2];	/* direct/root base, then NULL */
	int vptr_offset;
	int dtor_index;
	void **secondary_vtable;
	int secondary_dtor;
	int group_start;
	int secondary_offset;
	void *signature;		/* vptr[-3]: identifies this table */
	void *before[2];		/* vptr[-2] whole-object, vptr[-1] typeinfo */
	void *table[2 + MW_VT_WORDS];
};

static struct mw_vtable_entry mw_vtables[64];
static int mw_vtable_count;
static int mw_vtable_lock;

static void lock_tables(void)
{
	while (__sync_lock_test_and_set(&mw_vtable_lock, 1))
		;
}

static void unlock_tables(void)
{
	__sync_lock_release(&mw_vtable_lock);
}

/* A Metrowerks caller supplies a signed halfword flag.  Its one vtable
   destructor slot must preserve the choice between GCC's complete and
   deleting destructors for -1, 0 and positive values.  */
static void *
beos_mw_destroy_at(void *object, int flag, int offset)
{
	int i;
	void *vptr;
	if (object == NULL)
		return object;
	memcpy(&vptr, (char *)object + offset, sizeof(vptr));
	lock_tables();
	for (i = 0; i < mw_vtable_count; ++i)
		{
			struct mw_vtable_entry *entry = &mw_vtables[i];
			void **source;
			int dtor;
			if (offset == entry->vptr_offset && vptr == entry->table)
				{
					source = entry->key;
					dtor = entry->dtor_index;
				}
			else if (offset == 0 && entry->secondary_vtable && vptr ==
				 &entry->table[2 + entry->group_start])
				{
					source = entry->secondary_vtable;
					dtor = entry->secondary_dtor;
				}
			else
				continue;
			if (dtor < 0)
				abort();
			void (*destroy)(void *) = (void (*)(void *))
				source[dtor + ((int16_t)flag > 0)];
			unlock_tables();
			destroy(object);
			return object;
		}
	abort();
}

static void *beos_mw_destroy0(void *object, int flag)
{
	return beos_mw_destroy_at(object, flag, 0);
}

static void *beos_mw_destroy4(void *object, int flag)
{
	return beos_mw_destroy_at(object, flag, 4);
}

static void *
beos_mw_type_info_named(const char *name)
{
	int i;

	if (name == NULL || *name == 0)
		return NULL;
	for (i = 0; i < mw_vtable_count; i++)
		if (mw_vtables[i].type_info.name != NULL
		    && strcmp(mw_vtables[i].type_info.name, name) == 0)
			return &mw_vtables[i].type_info;
	return NULL;
}

void
__beos_mw_install_vptr(void *object, void *gcc_vtable, void *const *base,
	int vptr_offset, int dtor_index, const char *name,
	const char *base_name, int group_start, int group_words,
	int secondary_offset, void **secondary_vt, int secondary_dtor,
	int secondary_mask, int gcc_slots)
{
	struct mw_vtable_entry *entry = 0;
	void *type_info;
	int i;
	int created = 0;
	if (gcc_slots < 0 || gcc_slots > MW_VT_WORDS
	    || (dtor_index >= 0 && dtor_index >= gcc_slots - 1)
	    || dtor_index < -1 || (vptr_offset != 0 && vptr_offset != 4)
	    || group_start < 0 || group_words < 0
	    || group_words > MW_VT_WORDS || group_start > MW_VT_WORDS - group_words)
		abort();
	lock_tables();

	for (i = 0; i < mw_vtable_count; i++)
		if (mw_vtables[i].key == gcc_vtable)
			{
				entry = &mw_vtables[i];
				break;
			}

	if (entry == 0)
		{
			if (mw_vtable_count
			    >= (int) (sizeof (mw_vtables) / sizeof (mw_vtables[0])))
				abort();
			entry = &mw_vtables[mw_vtable_count++];
			created = 1;
			entry->key = gcc_vtable;
			entry->vptr_offset = vptr_offset;
			entry->dtor_index = dtor_index;
			entry->secondary_vtable = secondary_vt;
			entry->secondary_dtor = secondary_dtor;
			entry->secondary_offset = secondary_offset;
			entry->group_start = group_start;

			/* A Metrowerks type_info for this class.  The base
			   list currently names the validated root base.  */
			/* If the immediate base is itself a translated GCC
			   class, chain to its Metrowerks type_info; otherwise
			   name the validated Metrowerks root.  */
			entry->bases[0].type = beos_mw_type_info_named (base_name);
			if (entry->bases[0].type == NULL)
				entry->bases[0].type = base[0];
			entry->bases[0].offset = 0;
			entry->bases[1].type = 0;
			entry->bases[1].offset = 0;
			entry->type_info.name = name;
			entry->type_info.bases = entry->bases;
			type_info = &entry->type_info;
			entry->signature = (void *) MW_VT_SIGNATURE;
			/* Keep the Itanium vtable prefix intact so that
			   dynamic_cast can read the whole-object offset and the
			   typeinfo.  vptr[-1] is the class's own Itanium
			   typeinfo when it was built with -frtti, and 0
			   otherwise.  */
			/* A secondary base keeps its nontrivial
			   offset-to-top; dynamic_cast uses it.  */
			entry->before[0] = ((void **) gcc_vtable)[-2];
			entry->before[1] = ((void **) gcc_vtable)[-1];
			entry->table[0] = type_info;
			entry->table[1] = 0;

			/* Metrowerks embeds a secondary base's vtable group in
			   the middle of the primary table.  BMenuItem and the
			   BControl family embed BInvoker's 11-word group
			   ([type_info][offset][nine slots]).  Copy the stock
			   base table through that group, then overlay the GCC
			   class's overrides at their shifted MW slots.  */
			if (group_start > 0)
				{
					int copy_end = group_start + group_words;
					int j;

					if (copy_end > MW_VT_WORDS)
						copy_end = MW_VT_WORDS;
					for (i = 0; i < copy_end; i++)
						entry->table[2 + i] = base[2 + i];
					for (j = 0; j < MW_VT_WORDS; j++)
						{
							int src;

							if (dtor_index >= 0)
								{
									if (j < dtor_index)
										src = j;
									else if (j == dtor_index)
										src = j + 1;
									else if (j < group_start)
										src = j + 1;
									else if (j < group_start
										 + group_words)
										continue;
									else
										src = j - group_words + 1;
								}
							else
								{
									if (j < group_start)
										src = j;
									else if (j < group_start
										 + group_words)
										continue;
									else
										src = j - group_words + 1;
								}
							if (src >= 0 && src < gcc_slots
							    && src < MW_VT_WORDS)
								entry->table[2 + j] =
									((void **) gcc_vtable)[src];
						}

					/* Overlay the slots this GCC class
					   overrides.  The stock group above
					   supplies adjustor thunks for every
					   inherited method; a GCC override is
					   only reachable through the secondary
					   vtable's _ZThn48_ thunk, which
					   subtracts the secondary subobject
					   offset before calling the override.
					   secondary_mask is indexed by Itanium
					   slot.  */
					if (secondary_vt != 0
					    && group_words > 2)
						{
							int slots = group_words - 2;
							int s;

							for (s = 0; s < slots; s++)
								{
									int g
									  = secondary_dtor == 0
									    ? (s == 0 ? 1 : s + 1)
									    : s;

									if (((unsigned)
									     secondary_mask
									     & (1u << g)) != 0)
										entry->table[2 + group_start
											     + 2 + s] =
											secondary_vt[g];
								}
						}
				}
			/* Both ABIs keep virtual functions in declaration
			   order, so the destructor sits at the same index
			   in both tables.  Itanium has two entries (complete
			   and deleting); Metrowerks has one.  Copy the slots
			   before it unchanged, collapse the pair, and shift
			   the following slots down by one.  BFlattenable is
			   the case that makes this visible: its destructor
			   is declared after the pure virtuals, at slot 6.  */
			else if (dtor_index >= 0)
				{
					int d = dtor_index;

					for (i = 0; i < d; i++)
						entry->table[2 + i] =
							i < gcc_slots
							? ((void **) gcc_vtable)[i] : 0;
					entry->table[2 + d] =
						d + 1 < gcc_slots
						? ((void **) gcc_vtable)[d + 1] : 0;
					for (i = d + 2; i < MW_VT_WORDS; i++)
						entry->table[2 + i - 1] =
							i < gcc_slots
							? ((void **) gcc_vtable)[i] : 0;
				}
			else
				{
					for (i = 0; i < MW_VT_WORDS; i++)
						entry->table[2 + i] =
							i < gcc_slots
							? ((void **) gcc_vtable)[i] : 0;
				}
		}

	/* Replace the single native destructor slot with a flag-aware bridge. */
	if (created && dtor_index >= 0)
		entry->table[2 + dtor_index] = vptr_offset == 4
			? (void *)beos_mw_destroy4 : (void *)beos_mw_destroy0;
	if (created && secondary_vt && secondary_dtor >= 0 && group_start > 0
	    && ((unsigned)secondary_mask & (3u << secondary_dtor)))
		entry->table[2 + group_start + 2 + secondary_dtor]
			= (void *)beos_mw_destroy0;

	void *installed = &entry->table[0];
	memcpy((char *)object + vptr_offset, &installed, sizeof(installed));

	/* The stock BFile/BDirectory constructor points the secondary
	   BPositionIO/BEntryList vptr into the stock group.  GCC's constructor
	   may replace it with an Itanium construction table, so restore it to
	   the translated group (whose slots are the stock adjustor thunks).  */
	if (secondary_offset != 0 && group_start > 0)
		{
			installed = &entry->table[2 + group_start];
			memcpy((char *)object + secondary_offset, &installed, sizeof(installed));
		}
	unlock_tables();
}
