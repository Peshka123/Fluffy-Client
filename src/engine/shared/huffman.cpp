/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "huffman.h"

extern "C" void fluffy_huffman_init();
extern "C" int fluffy_huffman(const void *, int, void *, int, int);

void CHuffman::Init()
{
	fluffy_huffman_init();
}

int CHuffman::Compress(const void *pInput, int InputSize, void *pOutput, int OutputSize) const
{
	return fluffy_huffman(pInput, InputSize, pOutput, OutputSize, 0);
}

int CHuffman::Decompress(const void *pInput, int InputSize, void *pOutput, int OutputSize) const
{
	return fluffy_huffman(pInput, InputSize, pOutput, OutputSize, 1);
}
