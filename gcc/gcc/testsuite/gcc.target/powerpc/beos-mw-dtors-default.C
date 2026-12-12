/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-O0 -mcpu=603e -fno-rtti -fno-exceptions -fdump-tree-gimple" } */

#include "beos-mw-dtors.h"

/* The default GCC convention passes this without a Metrowerks flag.  */
/* { dg-final { scan-tree-dump-times {Plain::~Plain \([^,\n]+\);} 3 "gimple" } } */
/* { dg-final { scan-tree-dump-not {Plain::~Plain \([^\n]*, [02]\);} "gimple" } } */
/* { dg-final { scan-tree-dump-not {OBJ_TYPE_REF[^\n]*\([^\n]*, [02]\);} "gimple" } } */
