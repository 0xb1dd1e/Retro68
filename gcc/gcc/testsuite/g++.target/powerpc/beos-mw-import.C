/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi" } */

extern int mw_imported (int)
  __attribute__ ((beos_mw_import ("mw_imported__Fi")));
extern int mw_data __attribute__ ((beos_mw_import ("mw_data")));
extern int ordinary_gcc_import (int);

int
call_native_import (int value)
{
  return mw_imported (value) + mw_data + ordinary_gcc_import (value);
}

/* The hook must emit the explicit names exactly.  */
/* { dg-final { scan-assembler "mw_imported__Fi" } } */
/* { dg-final { scan-assembler "mw_data" } } */
/* Unmarked declarations keep their ordinary Itanium name.  */
/* { dg-final { scan-assembler "_Z19ordinary_gcc_importi" } } */
