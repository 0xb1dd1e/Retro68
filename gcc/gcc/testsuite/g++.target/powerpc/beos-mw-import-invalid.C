/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi" } */

extern int conflicting_import ()
  __attribute__ ((beos_mw_import ("mw_name_one")));
extern int conflicting_import () // { dg-error "" }
  __attribute__ ((beos_mw_import ("mw_name_two")));

extern int late_import () asm ("ordinary_gcc_name");
int call_before_import_marker () { return late_import (); }
extern int late_import () // { dg-error "" }
  __attribute__ ((beos_mw_import ("mw_late_import")));

extern int defined_import ()
  __attribute__ ((beos_mw_import ("mw_defined_import")));
int
defined_import () // { dg-error "" }
{
  return 0;
}

extern int defined_data __attribute__ ((beos_mw_import ("mw_defined_data")));
int defined_data = 1; // { dg-error "" }

extern int malformed_import () // { dg-error "" }
  __attribute__ ((beos_mw_import ("mw\0bad")));
