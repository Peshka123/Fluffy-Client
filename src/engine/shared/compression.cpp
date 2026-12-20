/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "compression.h"

#include <base/dbg.h>

extern "C" int fluffy_encode(unsigned char *, int, int);
extern "C" int fluffy_decode(const unsigned char *, int *, int);
extern "C" int fluffy_codec(const void *, int, void *, int, int);

unsigned char *CVariableInt::Pack(unsigned char *pDst, int Value, int Size)
{
	const int Used = fluffy_encode(pDst, Value, Size);
	return Used > 0 ? pDst + Used : nullptr;
}

const unsigned char *CVariableInt::Unpack(const unsigned char *pSrc, int *pValue, int Size)
{
	const int Used = fluffy_decode(pSrc, pValue, Size);
	return Used > 0 ? pSrc + Used : nullptr;
}

long CVariableInt::Compress(const void *pSrc, int Size, void *pDst, int Capacity)
{
	dbg_assert(Size % sizeof(int) == 0, "invalid bounds");
	return fluffy_codec(pSrc, Size, pDst, Capacity, 0);
}

long CVariableInt::Decompress(const void *pSrc, int Size, void *pDst, int Capacity)
{
	dbg_assert(Capacity % sizeof(int) == 0, "invalid bounds");
	return fluffy_codec(pSrc, Size, pDst, Capacity, 1);
}
