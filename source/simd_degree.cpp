module;

#include <blake3/platform.h>

export module blake3.simd_degree;

import blake3.get_cpu_features;
import std_module;

namespace blake3 {

export constexpr auto simd_degree() -> std::size_t {
#if defined(BLAKE3_IS_X86)
	auto const features = get_cpu_features();
	if (features.avx512) {
		return 16;
	} else if (features.avx2) {
		return 8;
	} else if (features.sse41) {
		return 4;
	} else if (features.sse2) {
		return 4;
	} else {
		return 1;
	}
#elif defined __ARM_NEON
	return 4;
#else
	return 1;
#endif
}

} // namespace blake3