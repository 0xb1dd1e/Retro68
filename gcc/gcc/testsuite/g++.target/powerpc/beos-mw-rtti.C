/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-O0 -mcpu=603e -fmetrowerks-abi -fdump-tree-gimple" } */

struct BMessage { unsigned what; virtual ~BMessage (); };
struct Side { virtual ~Side (); };
struct Derived : BMessage, Side {};

Derived *cast_pointer (BMessage *p) { return dynamic_cast<Derived *> (p); }
Derived &cast_reference (BMessage &p) { return dynamic_cast<Derived &> (p); }
Side *cast_secondary (BMessage *p) { return dynamic_cast<Side *> (p); }
void *cast_void (BMessage *p) { return dynamic_cast<void *> (p); }

/* Runtime cast results must be tested before subtracting the vptr offset.
   Otherwise a failed cast produces (void *) -4 and a reference cast misses
   its bad_cast check. */
/* { dg-final { scan-tree-dump-times {if \(D\.[0-9]+ != 0B\)} 3 "gimple" } } */
/* { dg-final { scan-tree-dump-times {__cxxabiv1::__dynamic_cast} 3 "gimple" } } */
/* { dg-final { scan-tree-dump-times {__beos_mw_dynamic_cast_native} 3 "gimple" } } */
/* { dg-final { scan-tree-dump-times {__cxa_bad_cast} 1 "gimple" } } */
/* { dg-final { scan-tree-dump-times {__beos_mw_headof} 1 "gimple" } } */
