/* Experimental shared-image lifecycle test for the BeOS ABI wrapper. */
#include <stdio.h>

static int state;

struct AddonMarker {
    AddonMarker() { state = 42; printf("addon init\n"); }
    ~AddonMarker() { state = 73; printf("addon term\n"); }
} marker;

extern "C" int addon_value() { return state; }
