/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi" } */
#include "beos-mw-import-1.H"

int
call_pch_native_import (int value)
{
  return pch_native_import (value);
}

/* The serialized declaration must retain its exact import name.  */
/* { dg-final { scan-assembler "pch_native_import__Fi" } } */
