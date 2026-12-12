/* Ported from memsom/beos-powerpc-compiler a5ba158db15b73e5fc1ffeb417ba431e74f59cac. */
/* PEF shared-library construction and destruction.
 *
 * MakePEF records these functions in the loader header's init/term
 * entry points.  BeOS calls the init vector after loading and the term
 * vector before unloading an add-on.  Each walks the image's exports for
 * GCC's _GLOBAL__I_/_GLOBAL__D_ function descriptors and _GLOBAL__F_
 * DWARF EH frames.
 *
 * The vectors are ordinary GCC function descriptors: two words (code,
 * TOC), which is what the BeOS loader expects for an init/term entry.
 */
typedef int image_id;

typedef struct {
	int id;
	int type;
	int sequence;
	int init_order;
	void (*init_routine)(void);
	void (*term_routine)(void);
	int device;
	long long node;
	char name[1024];
	void *text;
	void *data;
	int text_size;
	int data_size;
} image_info;

extern int _get_next_image_info(int team, int *cookie, image_info *info,
	unsigned long size);
extern int get_nth_image_symbol(image_id image, int index, char *name,
	int *nameSize, int *symbolClass, void **pointer);
extern void __register_frame(void *begin);
extern void __deregister_frame(void *begin);

static int starts_with(const char *text, const char *prefix)
{
	while (*prefix != 0) {
		if (*text++ != *prefix++)
			return 0;
	}
	return 1;
}

/* A static anchor lives in this image's data section.  Match it against
 * the loaded images (the team also contains the executable and the
 * system libraries).  Using a data symbol avoids taking the address of
 * beos_lib_init, whose TOC entry would otherwise shadow the function
 * descriptor the loader needs. */
static int anchor;

static image_id
own_image(void)
{
	image_info info;
	int cookie = 0;
	char *self = (char *) &anchor;

	while (_get_next_image_info(0, &cookie, &info,
			(unsigned long) sizeof(info)) == 0) {
		char *data = (char *) info.data;
		char *text = (char *) info.text;
		if (data != 0 && self >= data && self < data + info.data_size)
			return info.id;
		if (text != 0 && self >= text && self < text + info.text_size)
			return info.id;
	}
	return -1;
}

static void
run_symbols(image_id image, const char *prefix)
{
	int index;

	for (index = 0; ; index++) {
		char name[512];
		int name_size = (int) sizeof(name);
		int symbol_class = 0;
		void *pointer = 0;
		if (get_nth_image_symbol(image, index, name, &name_size,
				&symbol_class, &pointer) != 0)
			break;
		if (pointer != 0 && starts_with(name, prefix))
			((void (*)(void)) pointer)();
	}
}

static void
run_frames(image_id image, int deregister)
{
	int index;

	for (index = 0; ; index++) {
		char name[512];
		int name_size = (int) sizeof(name);
		int symbol_class = 0;
		void *pointer = 0;
		if (get_nth_image_symbol(image, index, name, &name_size,
				&symbol_class, &pointer) != 0)
			break;
		if (pointer == 0 || !starts_with(name, "_GLOBAL__F_"))
			continue;
		if (deregister)
			__deregister_frame(pointer);
		else
			__register_frame(pointer);
	}
}

static int initialized;
static int terminated;

void
beos_lib_init(void)
{
	image_id image;

	if (initialized)
		return;
	initialized = 1;
	image = own_image();
	if (image >= 0) {
		/* A loaded add-on never runs _start, so register its DWARF
		   EH frames before its constructors run. */
		run_frames(image, 0);
		run_symbols(image, "_GLOBAL__I_");
	}
}

void
beos_lib_term(void)
{
	image_id image;

	if (!initialized || terminated)
		return;
	terminated = 1;
	image = own_image();
	if (image >= 0) {
		run_symbols(image, "_GLOBAL__D_");
		/* Drop the image's FDEs before unload_add_on releases it. */
		run_frames(image, 1);
	}
}
