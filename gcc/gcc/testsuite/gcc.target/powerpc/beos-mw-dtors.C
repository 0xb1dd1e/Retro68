/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-O0 -mcpu=603e -fno-rtti -fno-exceptions -fmetrowerks-abi -fdump-tree-gimple" } */

#include "beos-mw-dtors.h"

/* A nonvirtual delete calls the ordinary destructor with 0, then calls
   operator delete separately.  A virtual delete selects the deleting
   destructor and passes 2.  */
/* { dg-final { scan-tree-dump-times {Plain::~Plain \([^,\n]+, 0\);} 3 "gimple" } } */
/* { dg-final { scan-tree-dump-times {OBJ_TYPE_REF[^\n]*\([^\n]*, 0\);} 1 "gimple" } } */
/* { dg-final { scan-tree-dump-times {OBJ_TYPE_REF[^\n]*\([^\n]*, 2\);} 1 "gimple" } } */
