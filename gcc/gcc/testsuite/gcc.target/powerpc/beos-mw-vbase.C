/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi" } */
struct BMessage { unsigned what; virtual ~BMessage (); };
struct Derived : virtual BMessage {}; /* { dg-error "virtual inheritance from a Metrowerks class is not supported" } */
