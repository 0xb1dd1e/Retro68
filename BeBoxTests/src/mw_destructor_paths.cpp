/* GCC-derived BMessage destruction through primary and GCC secondary bases. */
#include <app/Message.h>
#include <stdio.h>

static int destroyed, freed;
struct Tail { virtual ~Tail() {} };
struct Derived : BMessage, Tail {
    ~Derived() override { ++destroyed; }
    static void operator delete(void *p) { ++freed; ::operator delete(p); }
};

int main()
{
    Derived *first = new Derived;
    BMessage *primary = first;
    delete primary;
    int primary_destroyed = destroyed, primary_freed = freed;

    Derived *second = new Derived;
    Tail *secondary = second;
    delete secondary;
    int secondary_destroyed = destroyed - primary_destroyed;
    int secondary_freed = freed - primary_freed;

    printf("native-dtor primary=%d/%d secondary=%d/%d\n",
           primary_destroyed, primary_freed, secondary_destroyed,
           secondary_freed);
    return primary_destroyed == 1 && primary_freed == 1
        && secondary_destroyed == 1 && secondary_freed == 1 ? 0 : 1;
}
