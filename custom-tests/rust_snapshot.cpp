#include <cassert>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

extern "C" int fluffy_snapshot(const void *, size_t, size_t, unsigned *);
extern "C" int fluffy_delta(const int *, const int *, int *, int, uint64_t *);

int main()
{
	std::mt19937 Rng(374);
	for(int Test = 0; Test < 100000; ++Test)
	{
		int Count = Rng() % 32;
		std::vector<int> Data(2 + Count);
		Data[1] = Count;
		unsigned Expected = 0;
		for(int i = 0; i < Count; ++i)
		{
			Data[2 + i] = 4 * (Data.size() - 2 - Count);
			Data.push_back(Rng());
			for(int n = Rng() % 12; n; --n)
			{
				Data.push_back(Rng());
				Expected += unsigned(Data.back());
			}
		}
		Data[0] = 4 * (Data.size() - 2 - Count);
		unsigned Sum = 0;
		const size_t Bytes = 4 * Data.size();
		assert(fluffy_snapshot(Data.data(), Bytes, 1024, &Sum) && Sum == Expected);
		assert(!fluffy_snapshot(Data.data(), Bytes - 1, 1024, nullptr));
		if(Count)
		{
			Data[2 + Rng() % Count] = -4;
			assert(!fluffy_snapshot(Data.data(), Bytes, 1024, nullptr));
		}
		int Past[32], Current[32], Delta[32], Restored[32];
		uint64_t Rate = UINT64_MAX - 100, Bits = Rate;
		int Changed = 0;
		for(int i = 0; i < Count; ++i)
		{
			Past[i] = Rng();
			int D = int(Rng()) >> (Rng() % 32);
			Current[i] = int(unsigned(Past[i]) + unsigned(D));
			Changed |= D;
			if(!D)
				Bits++;
			else
			{
				Bits += 8;
				for(unsigned V = unsigned(D < 0 ? ~D : D) >> 6; V; V >>= 7)
					Bits += 8;
			}
		}
		assert(fluffy_delta(Past, Current, Delta, Count, nullptr) == Changed);
		fluffy_delta(Past, Delta, Restored, Count, &Rate);
		assert(Rate == Bits);
		for(int i = 0; i < Count; ++i)
			assert(Restored[i] == Current[i]);
	}
	puts("PASS: 100000 snapshot and delta cases");
}
