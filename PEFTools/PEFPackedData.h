/*
 * PEF pattern-initialized data (packed data sections).
 *
 * The PEF data section can be stored as a sequence of pattern opcodes
 * instead of raw bytes.  The BeOS loader instantiates the section by
 * running those opcodes.  These helpers implement Apple's encoding:
 *
 *   bits 7..5  opcode
 *   bits 4..0  count (0 means a 7-bit-per-byte argument follows)
 *
 * See "Pattern-Initialized Data" in Apple's PEF documentation.
 */
#ifndef PEF_PACKED_DATA_H
#define PEF_PACKED_DATA_H

#include <cstddef>
#include <cstdint>
#include <vector>

/* Expand SRC into exactly DST_SIZE bytes.  Returns false on a malformed
   stream or if it would overrun the destination. */
bool PEFPackedDataDecompress(const uint8_t* src, size_t srcSize,
	uint8_t* dst, size_t dstSize);

/* Produce the shortest stream this simple encoder can make.  It uses
   zeros, repeated 1/2/4-byte patterns and literal blocks.  The caller
   keeps the uncompressed section when the result is not smaller. */
std::vector<uint8_t> PEFPackedDataCompress(const uint8_t* data, size_t size);

#endif
