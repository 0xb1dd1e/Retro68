/* BeOS PowerPC TOC restoration, ported from memsom/retro68-beos
   59f2ef41a4 and adapted to GCC 16's 32-bit AIX implementation.  Some
   unwind contexts have an invalid LR, so only inspect plausible code. */

#define BEOS_LR_REGNO 65
#define MD_FROB_UPDATE_CONTEXT(CTX, FS)                                   \
  do {                                                                 \
    if ((FS)->regs.how[2] == REG_UNSAVED)                                \
      {                                                                \
        unsigned int *insn                                             \
          = (unsigned int *) _Unwind_GetGR ((CTX), BEOS_LR_REGNO);        \
	if ((unsigned long) insn >= 0x1000 \
	    && *insn == 0x80410014) \
          _Unwind_SetGRPtr ((CTX), 2, (CTX)->cfa + 20);                  \
      }                                                                \
  } while (0)
