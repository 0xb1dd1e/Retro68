/* BeOS R5 image enumeration ABI used without requiring SDK headers. */
#ifndef RETRO68_BEOS_IMAGE_H
#define RETRO68_BEOS_IMAGE_H

typedef struct {
    int id, type, sequence, init_order;
    void (*init_routine)(void);
    void (*term_routine)(void);
    int device;
    long long node;
    char name[1024];
    void *text, *data;
    int text_size, data_size;
} retro68_image_info;

extern int _get_next_image_info(int, int *, retro68_image_info *, unsigned long);
extern int get_image_symbol(int, const char *, int, void **);
#endif
