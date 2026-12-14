/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "" } */

extern int mw_import_disabled (int)
  __attribute__ ((beos_mw_import ("mw_import_disabled")));

int
call_without_mw_abi (int value)
{
  return mw_import_disabled (value);
}

/* The attribute is inert when the experimental ABI option is disabled.  */
/* { dg-final { scan-assembler "_Z18mw_import_disabledi" } } */
