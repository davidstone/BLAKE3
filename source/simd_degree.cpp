module;

#include <blake3/platform.h>

export module blake3.simd_degree;

import blake3.get_cpu_features;

import bounded;
import std_module;

using namespace bounded::literal;

namespace blake3 {

#if defined(BLAKE3_USE_ASM)
export using simd_degree_t = bounded::integer<1, 16>;
#else
export using simd_degree_t = bounded::constant_t<1>;
#endif

export constexpr auto simd_degree() -> simd_degree_t {
#if defined(BLAKE3_USE_ASM)
	auto const features = get_cpu_features();
	if (features.avx512) {
		return 16_bi;
	} else if (features.avx2) {
		return 8_bi;
	} else if (features.sse41) {
		return 4_bi;
	} else if (features.sse2) {
		return 4_bi;
	} else {
		return 1_bi;
	}
#else
	return 1_bi;
#endif
}

} // namespace blake3
