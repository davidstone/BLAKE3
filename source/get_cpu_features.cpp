module;

#include <blake3/platform.h>

#if defined(BLAKE3_IS_X86)
	#include <immintrin.h>
#endif

export module blake3.get_cpu_features;

import std_module;

#if defined(BLAKE3_IS_X86)

namespace blake3 {

auto xgetbv() -> std::uint64_t {
	std::uint32_t eax = 0, edx = 0;
	__asm__ __volatile__("xgetbv\n" : "=a"(eax), "=d"(edx) : "c"(0));
	return (static_cast<std::uint64_t>(edx) << 32) | eax;
}

auto cpuid(std::uint32_t out[4], std::uint32_t id) -> void {
#if defined(__i386__) || defined(_M_IX86)
	__asm__ __volatile__(
		"movl %%ebx, %1\n"
		"cpuid\n"
		"xchgl %1, %%ebx\n"
		: "=a"(out[0]), "=r"(out[1]), "=c"(out[2]), "=d"(out[3])
		: "a"(id)
	);
#else
	__asm__ __volatile__("cpuid\n"
		: "=a"(out[0]), "=b"(out[1]), "=c"(out[2]), "=d"(out[3])
		: "a"(id));
#endif
}

auto cpuidex(std::uint32_t out[4], std::uint32_t id, std::uint32_t sid) -> void {
#if defined(__i386__) || defined(_M_IX86)
	__asm__ __volatile__(
		"movl %%ebx, %1\n"
		"cpuid\n"
		"xchgl %1, %%ebx\n"
		: "=a"(out[0]), "=r"(out[1]), "=c"(out[2]), "=d"(out[3])
		: "a"(id), "c"(sid)
	);
#else
	__asm__ __volatile__("cpuid\n"
		: "=a"(out[0]), "=b"(out[1]), "=c"(out[2]), "=d"(out[3])
		: "a"(id), "c"(sid));
#endif
}


export enum cpu_feature {
	SSE2 = 1 << 0,
	SSSE3 = 1 << 1,
	SSE41 = 1 << 2,
	AVX = 1 << 3,
	AVX2 = 1 << 4,
	AVX512F = 1 << 5,
	AVX512VL = 1 << 6,
	/* ... */
	UNDEFINED = 1 << 30
};

auto g_cpu_features = std::atomic<int>(UNDEFINED);

export auto set_cpu_feature_for_tests(int const value) -> void {
	g_cpu_features.store(value);
}

export auto get_cpu_features() -> cpu_feature {
	auto features = g_cpu_features.load();
	if (features != UNDEFINED) {
		return static_cast<cpu_feature>(features);
	} else {
		std::uint32_t regs[4] = {0};
		std::uint32_t * eax = &regs[0];
		std::uint32_t * ebx = &regs[1];
		std::uint32_t * ecx = &regs[2];
		[[maybe_unused]] std::uint32_t * edx = &regs[3];
		features = 0;
		cpuid(regs, 0);
		auto const max_id = *eax;
		cpuid(regs, 1);
#if defined(__amd64__) || defined(_M_X64)
		features |= SSE2;
#else
		if (*edx & (1UL << 26)) {
			features |= SSE2;
		}
#endif
		if (*ecx & (1UL << 9)) {
			features |= SSSE3;
		}
		if (*ecx & (1UL << 19)) {
			features |= SSE41;
		}

		if (*ecx & (1UL << 27)) { // OSXSAVE
			std::uint64_t const mask = xgetbv();
			if ((mask & 6) == 6) { // SSE and AVX states
				if (*ecx & (1UL << 28)) {
					features |= AVX;
				}
				if (max_id >= 7) {
					cpuidex(regs, 7, 0);
					if (*ebx & (1UL << 5)) {
						features |= AVX2;
					}
					if ((mask & 224) == 224) { // Opmask, ZMM_Hi256, Hi16_Zmm
						if (*ebx & (1UL << 31)) {
							features |= AVX512VL;
						}
						if (*ebx & (1UL << 16)) {
							features |= AVX512F;
						}
					}
				}
			}
		}
		g_cpu_features.store(features);
		return static_cast<cpu_feature>(features);
	}
}

} // namespace blake3

#endif // defined(BLAKE3_IS_X86)
