#include "PEFPackedData.h"

#include <cstring>

namespace {

enum
{
	kPEFPkDataZero = 0,
	kPEFPkDataBlock = 1,
	kPEFPkDataRepeat = 2,
	kPEFPkDataRepeatBlock = 3,
	kPEFPkDataRepeatZero = 4
};

bool
readArgument(const uint8_t*& p, const uint8_t* end, uint32_t& value)
{
	value = 0;
	for (int i = 0; i < 5; i++)
	{
		if (p >= end)
			return false;
		uint8_t b = *p++;
		value = (value << 7) | (b & 0x7f);
		if ((b & 0x80) == 0)
			return true;
	}
	return false;
}

void
putArgument(std::vector<uint8_t>& out, uint32_t value)
{
	uint8_t bytes[5];
	int count = 0;

	do
	{
		bytes[count++] = value & 0x7f;
		value >>= 7;
	} while (value != 0 && count < 5);

	for (int i = count - 1; i >= 0; i--)
		out.push_back(bytes[i] | (i != 0 ? 0x80 : 0));
}

void
putInstruction(std::vector<uint8_t>& out, int opcode, uint32_t count)
{
	if (count < 32)
		out.push_back((uint8_t) ((opcode << 5) | count));
	else
	{
		out.push_back((uint8_t) (opcode << 5));
		putArgument(out, count);
	}
}

size_t
repeatPeriod(const uint8_t* data, size_t size)
{
	/* Repeated blocks in PEF data are usually transition vectors or
	   vtable entries, so try 4 first, then 2 and 1. */
	static const size_t periods[] = { 4, 2, 1 };
	for (size_t i = 0; i < sizeof(periods) / sizeof(periods[0]); i++)
	{
		size_t period = periods[i];
		if (size < period * 2)
			continue;
		size_t k = period;
		while (k < size && data[k] == data[k % period])
			k++;
		if (k / period >= 2 && k / period != 0)
			return period;
	}
	return 0;
}

} // namespace

bool
PEFPackedDataDecompress(const uint8_t* src, size_t srcSize, uint8_t* dst,
	size_t dstSize)
{
	const uint8_t* p = src;
	const uint8_t* end = src + srcSize;
	size_t written = 0;

	while (p < end)
	{
		uint8_t instruction = *p++;
		int opcode = instruction >> 5;
		uint32_t count = instruction & 0x1f;

		if (count == 0 && !readArgument(p, end, count))
			return false;

		switch (opcode)
		{
		case kPEFPkDataZero:
			if (written + count > dstSize)
				return false;
			memset(dst + written, 0, count);
			written += count;
			break;

		case kPEFPkDataBlock:
			if (written + count > dstSize
			    || (size_t) (end - p) < count)
				return false;
			memcpy(dst + written, p, count);
			p += count;
			written += count;
			break;

		case kPEFPkDataRepeat:
		{
			uint32_t repeat;
			if (!readArgument(p, end, repeat)
			    || count == 0
			    || written + (size_t) count * (repeat + 1) > dstSize
			    || (size_t) (end - p) < count)
				return false;
			repeat++;
			for (uint32_t i = 0; i < repeat; i++)
			{
				memcpy(dst + written, p, count);
				written += count;
			}
			p += count;
			break;
		}

		case kPEFPkDataRepeatBlock:
		{
			uint32_t customSize, repeat;
			if (!readArgument(p, end, customSize)
			    || !readArgument(p, end, repeat))
				return false;
			size_t raw = (size_t) count + (size_t) customSize * repeat;
			size_t result = (size_t) count + (size_t) customSize * (repeat + 1);
			if (written + result > dstSize
			    || (size_t) (end - p) < raw)
				return false;
			const uint8_t* common = p;
			const uint8_t* custom = p + count;
			for (uint32_t i = 0; i < repeat; i++)
			{
				memcpy(dst + written, common, count);
				written += count;
				memcpy(dst + written, custom, customSize);
				written += customSize;
				custom += customSize;
			}
			memcpy(dst + written, common, count);
			written += count;
			p += raw;
			break;
		}

		case kPEFPkDataRepeatZero:
		{
			uint32_t customSize, repeat;
			if (!readArgument(p, end, customSize)
			    || !readArgument(p, end, repeat))
				return false;
			size_t raw = (size_t) customSize * repeat;
			size_t result = (size_t) count + (size_t) customSize * (repeat + 1);
			if (written + result > dstSize
			    || (size_t) (end - p) < raw)
				return false;
			for (uint32_t i = 0; i < repeat; i++)
			{
				memset(dst + written, 0, count);
				written += count;
				memcpy(dst + written, p, customSize);
				written += customSize;
				p += customSize;
			}
			memset(dst + written, 0, count);
			written += count;
			break;
		}

		default:
			return false;
		}
	}
	return written == dstSize;
}

std::vector<uint8_t>
PEFPackedDataCompress(const uint8_t* data, size_t size)
{
	std::vector<uint8_t> out;
	size_t i = 0;

	while (i < size)
	{
		/* Zero fill. */
		size_t zeroes = 0;
		while (i + zeroes < size && data[i + zeroes] == 0)
			zeroes++;
		if (zeroes >= 4)
		{
			putInstruction(out, kPEFPkDataZero, (uint32_t) zeroes);
			i += zeroes;
			continue;
		}

		/* A short repeated block. */
		size_t period = repeatPeriod(data + i, size - i);
		if (period != 0)
		{
			size_t count = 0;
			while (i + count < size && data[i + count] == data[i + count % period])
				count++;
			size_t blocks = count / period;
			putInstruction(out, kPEFPkDataRepeat, (uint32_t) period);
			putArgument(out, (uint32_t) (blocks - 1));
			out.insert(out.end(), data + i, data + i + period);
			i += blocks * period;
			continue;
		}

		/* Literal block: stop before a zero run or a repeated block. */
		size_t literal = 0;
		while (i + literal < size && literal < 1024)
		{
			if (literal > 0 && data[i + literal] == 0)
			{
				size_t run = 0;
				while (i + literal + run < size
				       && data[i + literal + run] == 0)
					run++;
				if (run >= 4)
					break;
			}
			if (literal > 0 && repeatPeriod(data + i + literal,
							size - i - literal) != 0)
				break;
			literal++;
		}
		if (literal == 0)
			literal = 1;
		putInstruction(out, kPEFPkDataBlock, (uint32_t) literal);
		out.insert(out.end(), data + i, data + i + literal);
		i += literal;
	}
	return out;
}
