/* { dg-do link { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi -nostdlib -Wl,-e,main" } */
/* { dg-additional-sources "beos-mw-import-cross-tu-impl.C" } */

extern int native_import (int)
  __attribute__ ((beos_mw_import ("CrossTU__Fi")));
extern int ordinary_import (int);

int
main ()
{
  return native_import (1) + ordinary_import (2);
}
