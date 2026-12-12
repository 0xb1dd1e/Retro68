/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-O0 -mcpu=603e -fmetrowerks-abi -fno-rtti -fno-exceptions -Wno-invalid-offsetof -fdump-tree-gimple" } */

struct BMessage {
  unsigned what;
  virtual ~BMessage ();
  virtual void hook ();
};
struct Derived : BMessage { void hook (); };
struct Plain { int value; virtual ~Plain (); };
namespace user {
  struct BMessage { unsigned what; virtual ~BMessage (); };
}

static_assert (__builtin_offsetof (BMessage, what) == 0, "native layout");
static_assert (__builtin_offsetof (Derived, what) == 0, "inherited native layout");
static_assert (__builtin_offsetof (Plain, value) == 4, "ordinary GCC layout");
static_assert (__builtin_offsetof (user::BMessage, what) == 4, "namespaced GCC class");

Derived *construct () { return new Derived; }
void dispatch (Derived *p) { p->hook (); }

/* { dg-final { scan-tree-dump "__beos_mw_install_vptr" "gimple" } } */
/* { dg-final { scan-tree-dump "__beos_vtable_slot" "gimple" } } */
/* { dg-final { scan-assembler {_Z9constructv} } } */
