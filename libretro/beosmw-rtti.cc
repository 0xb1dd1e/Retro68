/* Adapted from memsom/beos-powerpc-compiler, commit
   a5ba158db15b73e5fc1ffeb417ba431e74f59cac, runtime/beos-rtti.cc. */

/* Itanium RTTI objects for the Metrowerks base classes.
 *
 * GCC's typeinfo for a class derived from a Be class references
 * _ZTI<Base>, which libbe does not provide.  These definitions give the
 * single-inheritance hierarchy the Metrowerks bases need so that
 * typeid/dynamic_cast work for GCC subclasses once the runtime points
 * the object's vptr[-1] at the class's Itanium typeinfo.
 *
 * Native Metrowerks objects are handled by the name/base-list parser below.
 */

#include <stddef.h>
#include <string.h>



extern "C" {

/* These are the Itanium class and single-inheritance RTTI records.
   Use constant records so they are usable before any global constructor
   runs and do not require BSS csects for dynamic C++ initialization. */
struct mw_class_type_info { const void *vptr; const char *name; };
struct mw_si_class_type_info { mw_class_type_info type; const void *base; };
extern const void *_ZTVN10__cxxabiv117__class_type_infoE[];
extern const void *_ZTVN10__cxxabiv120__si_class_type_infoE[];

extern const mw_class_type_info _ZTI11BArchivable = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "11BArchivable" };

extern const mw_si_class_type_info _ZTI8BHandler = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "8BHandler" }, (void *) &_ZTI11BArchivable };
extern const mw_si_class_type_info _ZTI5BView = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "5BView" }, (void *) &_ZTI8BHandler };
extern const mw_si_class_type_info _ZTI4BBox = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "4BBox" }, (void *) &_ZTI5BView };
extern const mw_si_class_type_info _ZTI5BMenu = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "5BMenu" }, (void *) &_ZTI5BView };
extern const mw_si_class_type_info _ZTI8BMenuBar = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "8BMenuBar" }, (void *) &_ZTI5BMenu };
extern const mw_si_class_type_info _ZTI8BControl = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "8BControl" }, (void *) &_ZTI5BView };
extern const mw_si_class_type_info _ZTI13BColorControl = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "13BColorControl" }, (void *) &_ZTI8BControl };
extern const mw_si_class_type_info _ZTI7BButton = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "7BButton" }, (void *) &_ZTI8BControl };
extern const mw_si_class_type_info _ZTI12BTextControl = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "12BTextControl" }, (void *) &_ZTI8BControl };
extern const mw_si_class_type_info _ZTI9BTextView = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "9BTextView" }, (void *) &_ZTI5BView };
extern const mw_si_class_type_info _ZTI9BListView = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "9BListView" }, (void *) &_ZTI5BView };
extern const mw_si_class_type_info _ZTI16BOutlineListView = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "16BOutlineListView" }, (void *) &_ZTI9BListView };
extern const mw_si_class_type_info _ZTI9BMenuItem = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "9BMenuItem" }, (void *) &_ZTI11BArchivable };
extern const mw_class_type_info _ZTI14BMessageFilter = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "14BMessageFilter" };
extern const mw_class_type_info _ZTI8BInvoker = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "8BInvoker" };
extern const mw_class_type_info _ZTI7BDataIO = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "7BDataIO" };
extern const mw_si_class_type_info _ZTI11BPositionIO = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "11BPositionIO" }, (void *) &_ZTI7BDataIO };
extern const mw_class_type_info _ZTI10BEntryList = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "10BEntryList" };
extern const mw_class_type_info _ZTI5BList = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "5BList" };
extern const mw_si_class_type_info _ZTI13_PointerList_ = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "13_PointerList_" }, (void *) &_ZTI5BList };
extern const mw_class_type_info _ZTI9BStatable = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "9BStatable" };
extern const mw_si_class_type_info _ZTI5BNode = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "5BNode" }, (void *) &_ZTI9BStatable };
extern const mw_si_class_type_info _ZTI5BFile = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "5BFile" }, (void *) &_ZTI5BNode };
extern const mw_si_class_type_info _ZTI10BDirectory = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "10BDirectory" }, (void *) &_ZTI5BNode };
extern const mw_si_class_type_info _ZTI7BLooper = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "7BLooper" }, (void *) &_ZTI8BHandler };
extern const mw_si_class_type_info _ZTI12BApplication = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "12BApplication" }, (void *) &_ZTI7BLooper };
extern const mw_si_class_type_info _ZTI7BWindow = { { _ZTVN10__cxxabiv120__si_class_type_infoE + 2, "7BWindow" }, (void *) &_ZTI7BLooper };
extern const mw_class_type_info _ZTI8BMessage = { _ZTVN10__cxxabiv117__class_type_infoE + 2, "8BMessage" };

}

/* typeid() on a pure Metrowerks object: its vtable keeps the MW
   type_info at vptr[0], not the Itanium type_info at vptr[-1].  Map the
   plain MW class name to the Itanium type_info we define for the Be
   bases; unknown MW classes fall back to the static type.  GCC-derived
   objects carry the translated table and keep a real Itanium type_info
   at vptr[-1]. */

extern "C" void *
__beos_mw_typeid(const void *object, int vptr_offset, void *static_type,
	int be_rooted)
{
	if (object == 0)
		return static_type;

	void *const *vptr;
	memcpy(&vptr, (const char *)object + vptr_offset, sizeof(vptr));

	if (!be_rooted)
		return vptr[-1];

	if (vptr[-3] == (void *) 0x4d575654)	/* "MWVT" */
		return vptr[-1];

	const void *mw_type = vptr[0];
	if (mw_type == 0)
		return static_type;
	const char *name = *(const char *const *) mw_type;

	static const struct
	{
		const char *name;
		void *type;
	} bases[] =
	{
		{ "BArchivable", (void *) &_ZTI11BArchivable },
		{ "BHandler", (void *) &_ZTI8BHandler },
		{ "BLooper", (void *) &_ZTI7BLooper },
		{ "BApplication", (void *) &_ZTI12BApplication },
		{ "BView", (void *) &_ZTI5BView },
		{ "BBox", (void *) &_ZTI4BBox },
		{ "BMenu", (void *) &_ZTI5BMenu },
		{ "BMenuBar", (void *) &_ZTI8BMenuBar },
		{ "BControl", (void *) &_ZTI8BControl },
		{ "BColorControl", (void *) &_ZTI13BColorControl },
		{ "BButton", (void *) &_ZTI7BButton },
		{ "BTextControl", (void *) &_ZTI12BTextControl },
		{ "BTextView", (void *) &_ZTI9BTextView },
		{ "BListView", (void *) &_ZTI9BListView },
		{ "BOutlineListView", (void *) &_ZTI16BOutlineListView },
		{ "BMenuItem", (void *) &_ZTI9BMenuItem },
		{ "BMessageFilter", (void *) &_ZTI14BMessageFilter },
		{ "BInvoker", (void *) &_ZTI8BInvoker },
		{ "BDataIO", (void *) &_ZTI7BDataIO },
		{ "BPositionIO", (void *) &_ZTI11BPositionIO },
		{ "BEntryList", (void *) &_ZTI10BEntryList },
		{ "BList", (void *) &_ZTI5BList },
		{ "BStatable", (void *) &_ZTI9BStatable },
		{ "BNode", (void *) &_ZTI5BNode },
		{ "BFile", (void *) &_ZTI5BFile },
		{ "BDirectory", (void *) &_ZTI10BDirectory },
		{ "BWindow", (void *) &_ZTI7BWindow },
		{ "BMessage", (void *) &_ZTI8BMessage },
	};

	if (name != 0)
		for (size_t i = 0; i < sizeof(bases) / sizeof(bases[0]); i++)
			if (strcmp(name, bases[i].name) == 0)
				return bases[i].type;

	return static_type;
}

/* dynamic_cast() for a Be-rooted static type.  GCC-derived objects keep
   a translated table and go through the normal Itanium __dynamic_cast;
   native Metrowerks objects carry an MW type_info name and base list at
   vptr[0], which we walk to adjust between the whole object and the
   requested base. */

struct mw_rtti_base
{
	const void *type;
	long offset;
};

struct mw_rtti
{
	const char *name;
	const mw_rtti_base *bases;
};

/* Return 0 for no match, 1 for one distinct subobject, and 2 for
   ambiguous offsets.  A base subobject can appear on more than one path,
   so equal offsets count once. */
static int
mw_find_base(const mw_rtti *type, const char *target, long *offset,
	int depth)
{
	if (type == 0 || depth > 32)
		return 0;
	int matches = 0;
	if (type->name != 0 && strcmp(type->name, target) == 0)
	{
		*offset = 0;
		matches = 1;
	}
	for (const mw_rtti_base *base = type->bases;
	     base != 0 && base->type != 0; base++)
	{
		long within;
		int found = mw_find_base((const mw_rtti *) base->type, target,
					 &within, depth + 1);
		if (found != 0)
		{
			long candidate = base->offset + within;
			if (matches == 0)
			{
				*offset = candidate;
				matches = found;
			}
			else if (*offset != candidate || found > 1)
				matches = 2;
		}
	}
	return matches;
}

extern "C" int
__beos_mw_is_translated(const void *object, int vptr_offset)
{
	if (object == 0)
		return 0;
	void *const *vptr;
	memcpy(&vptr, (const char *)object + vptr_offset, sizeof(vptr));
	return vptr[-3] == (void *) 0x4d575654;	/* "MWVT" */
}

extern "C" void *
__beos_mw_headof(const void *object, int vptr_offset)
{
	if (object == 0)
		return 0;
	void *const *vptr;
	memcpy(&vptr, (const char *)object + vptr_offset, sizeof(vptr));
	long offset = vptr[-3] == (void *)0x4d575654
		? ((const long *)vptr)[-2] : ((const long *)vptr)[1];
	return (void *)((const char *)object + offset);
}

extern "C" void *
__beos_mw_dynamic_cast_native(const void *object, int vptr_offset,
	const char *target_name)
{
	if (object == 0 || target_name == 0)
		return 0;

	void *const *vptr;
	memcpy(&vptr, (const char *)object + vptr_offset, sizeof(vptr));
	const mw_rtti *dynamic_type = (const mw_rtti *) vptr[0];
	long whole_offset = ((const long *) vptr)[1];
	long target_offset;

	if (mw_find_base(dynamic_type, target_name, &target_offset, 0) != 1)
		return 0;

	return (void *) ((char *) object + whole_offset + target_offset);
}
