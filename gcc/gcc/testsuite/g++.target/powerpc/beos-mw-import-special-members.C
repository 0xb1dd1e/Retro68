/* { dg-do compile { target powerpc-*-beos* } } */
/* { dg-options "-fmetrowerks-abi" } */

struct BFile
{
  BFile (const char *, unsigned long)
    __attribute__ ((beos_mw_import ("__ct__5BFileFPCcUl")));
  ~BFile () __attribute__ ((beos_mw_import ("__dt__5BFileFv")));
  long Position () const
    __attribute__ ((beos_mw_import ("Position__5BFileCFv")));
};

struct BNode
{
  int InitCheck () const
    __attribute__ ((beos_mw_import ("InitCheck__5BNodeCFv")));
};

struct BString
{
  BString (const char *)
    __attribute__ ((beos_mw_import ("__ct__7BStringFPCc")));
  ~BString () __attribute__ ((beos_mw_import ("__dt__7BStringFv")));
};
struct BPoint { };

struct BMessage
{
  int AddString (const char *, const char *)
    __attribute__ ((beos_mw_import ("AddString__8BMessageFPCcPCc")));
  int AddString (const char *, const BString &)
    __attribute__ ((beos_mw_import ("AddString__8BMessageFPCcRC7BString")));
  int AddPoint (const char *, BPoint)
    __attribute__ ((beos_mw_import ("AddPoint__8BMessageFPCc6BPoint")));
  int FindInt32 (const char *, long *) const
    __attribute__ ((beos_mw_import ("FindInt32__8BMessageCFPCcPl")));
};

extern int ordinary_import (int);
int
call_native_special_members ()
{
  BFile file ("path", 1);
  BString string_value ("value");
  BNode node;
  BMessage message;
  return file.Position () + node.InitCheck () + ordinary_import (1)
    + message.AddString ("one", "two")
    + message.AddString ("three", string_value)
    + message.AddPoint ("point", BPoint ())
    + message.FindInt32 ("number", 0L);
}

/* Constructor and destructor declarations must name the actual MW exports.  */
/* { dg-final { scan-assembler "__ct__5BFileFPCcUl" } } */
/* { dg-final { scan-assembler "__dt__5BFileFv" } } */
/* { dg-final { scan-assembler "__ct__7BStringFPCc" } } */
/* { dg-final { scan-assembler "__dt__7BStringFv" } } */
/* { dg-final { scan-assembler "Position__5BFileCFv" } } */
/* { dg-final { scan-assembler "InitCheck__5BNodeCFv" } } */
/* { dg-final { scan-assembler "AddString__8BMessageFPCcPCc" } } */
/* { dg-final { scan-assembler "AddString__8BMessageFPCcRC7BString" } } */
/* { dg-final { scan-assembler "AddPoint__8BMessageFPCc6BPoint" } } */
/* { dg-final { scan-assembler "FindInt32__8BMessageCFPCcPl" } } */
/* Unmarked imports retain GCC's assembler name.  */
/* { dg-final { scan-assembler "_Z15ordinary_importi" } } */
