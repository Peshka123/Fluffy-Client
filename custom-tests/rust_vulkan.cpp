#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

struct Region { int32_t x, y; uint32_t w, h; };
struct Raster { float view[6]; Region clip; };
extern "C" Raster fluffy_vk_raster(uint32_t, uint32_t, Region, Region, uint32_t);
#ifdef _WIN32
#define VKCALL __stdcall
#else
#define VKCALL
#endif
using Draw = void (VKCALL *)(void *, unsigned, unsigned, unsigned, int, unsigned);
extern "C" void fluffy_vk_tiles(void *, const char *const *, const unsigned *, size_t, Draw);

static void VKCALL Record(void *ctx, unsigned count, unsigned instances, unsigned start, int base, unsigned instance)
{
	assert(instances == 1 && base == 0 && instance == 0);
	auto &indices = *static_cast<std::vector<unsigned> *>(ctx);
	for(unsigned i = 0; i < count; ++i)
		indices.push_back(start + i);
}

int main()
{
	std::mt19937 rng(71);
	auto coord = [&]() { return int(rng() % 6000) - 1000; };
	auto extent = [&]() { return unsigned(1 + rng() % 6000); };
	std::vector<unsigned> expected, actual;
	for(int i = 0; i < 100000; ++i)
	{
		unsigned w = extent(), h = extent();
		Region view{coord(), coord(), extent(), extent()}, clip{coord(), coord(), extent(), extent()};
		auto result = fluffy_vk_raster(w, h, view, clip, i % 4);
		Region v = (i & 1) ? view : Region{0,0,w,h};
		Region r = (i & 2) ? Region{clip.x, int(h)-clip.y-int(clip.h), clip.w, clip.h} : Region{0,0,w,h};
		if(i & 1)
		{
			r.x = int(float(r.x) / w * v.w) + v.x;
			r.y = int(float(r.y) / h * v.h) + v.y;
			r.w = unsigned(float(r.w) / w * v.w);
			r.h = unsigned(float(r.h) / h * v.h);
		}
		r.x = std::max(r.x, 0);
		r.y = std::max(r.y, 0);
		Raster ref{{float(std::max(v.x,0)),float(std::max(v.y,0)),float(v.w),float(v.h),0,1},r};
		assert(!std::memcmp(&ref, &result, sizeof(ref)));
		expected.clear();
		actual.clear();
		const char *offsets[16];
		unsigned counts[16], start = 0;
		for(int j = 0; j < 16; ++j)
		{
			if(rng() % 3 == 0) start = rng() % 10000;
			offsets[j] = reinterpret_cast<const char *>(uintptr_t(start) * 4);
			counts[j] = 6 * (rng() % 8);
			for(unsigned k = 0; k < counts[j]; ++k)
				expected.push_back(start++);
		}
		fluffy_vk_tiles(&actual, offsets, counts, 16, Record);
		assert(expected == actual);
	}
	puts("PASS: 100000 viewport, clip and indexed tile stream comparisons");
}
