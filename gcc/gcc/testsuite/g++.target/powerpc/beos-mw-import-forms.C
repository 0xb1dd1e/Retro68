/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi" } */

struct RefQualified
{
  int value () & __attribute__ ((beos_mw_import ("value__11RefQualifiedFR")));
  int value () && __attribute__ ((beos_mw_import ("value__11RefQualifiedFO")));
  int operator+ (int) const
    __attribute__ ((beos_mw_import ("__pl__11RefQualifiedCFi")));
  int inspect () const
    __attribute__ ((beos_mw_import ("inspect__11RefQualifiedCFv")));
};

extern int callback (int)
  __attribute__ ((beos_mw_import ("callback__Fi")));
typedef int (*callback_type) (int);
callback_type get_callback () { return &callback; }

template <typename T> struct NativeTemplate
{
  T get () const;
};

template <> int NativeTemplate<int>::get () const
  __attribute__ ((beos_mw_import ("get__14NativeTemplateCFv")));

int
call_import_forms (RefQualified &lvalue, RefQualified &&rvalue)
{
  int (RefQualified::*member) () const = &RefQualified::inspect;
  return lvalue.value () + static_cast<RefQualified &&> (rvalue).value ()
    + (lvalue + 1) + (lvalue.*member) () + callback (1)
    + NativeTemplate<int> ().get ();
}

/* Preserve the explicit names for ref-qualified and operator declarations.  */
/* { dg-final { scan-assembler "value__11RefQualifiedFR" } } */
/* { dg-final { scan-assembler "value__11RefQualifiedFO" } } */
/* { dg-final { scan-assembler "__pl__11RefQualifiedCFi" } } */
/* A pointer-to-member call must still refer to the native implementation.  */
/* { dg-final { scan-assembler "inspect__11RefQualifiedCFv" } } */
/* Function address taking must use the same import name.  */
/* { dg-final { scan-assembler "callback__Fi" } } */
/* Explicit template specializations can carry native import names.  */
/* { dg-final { scan-assembler "get__14NativeTemplateCFv" } } */
