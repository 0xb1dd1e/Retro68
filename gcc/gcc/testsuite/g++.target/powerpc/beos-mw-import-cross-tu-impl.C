/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi" } */

extern "C" int native_import_impl (int) asm ("CrossTU__Fi");
extern "C" void gcc_ctor_init () asm (".__main");

extern "C" void
gcc_ctor_init ()
{
}

extern "C" int
native_import_impl (int value)
{
  return value;
}

int
ordinary_import (int value)
{
  return value;
}
