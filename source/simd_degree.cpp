export module blake3.simd_degree;

import bounded;
import std_module;

using namespace bounded::literal;

namespace blake3 {

export constexpr auto simd_degree =
#if defined(__AVX512F__)
	16_bi;
#elif defined(__AVX2__)
	8_bi;
#else
	4_bi;
#endif

} // namespace blake3
