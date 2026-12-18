export module blake3.util;

import blake3.constants;

import bounded;
import std_module;

using namespace bounded::literal;

namespace blake3 {

export constexpr auto counter_low(std::uint64_t counter) -> std::uint32_t {
	return static_cast<std::uint32_t>(counter);
}

export constexpr auto counter_high(std::uint64_t counter) -> std::uint32_t {
	return static_cast<std::uint32_t>(counter >> 32);
}

export inline auto load32(void const * src) -> std::uint32_t {
	std::uint8_t const * p = static_cast<std::uint8_t const *>(src);
	return
		(static_cast<std::uint32_t>(p[0]) << 0) |
		(static_cast<std::uint32_t>(p[1]) << 8) |
		(static_cast<std::uint32_t>(p[2]) << 16) |
		(static_cast<std::uint32_t>(p[3]) << 24);
}

export inline auto store32(void * dst, std::uint32_t w) -> void {
	std::uint8_t * p = static_cast<std::uint8_t *>(dst);
	p[0] = static_cast<std::uint8_t>(w >> 0);
	p[1] = static_cast<std::uint8_t>(w >> 8);
	p[2] = static_cast<std::uint8_t>(w >> 16);
	p[3] = static_cast<std::uint8_t>(w >> 24);
}

export inline auto store_cv_words(std::uint8_t bytes_out[32], cv_t const & cv) -> void {
	store32(&bytes_out[0 * 4], cv[0_bi]);
	store32(&bytes_out[1 * 4], cv[1_bi]);
	store32(&bytes_out[2 * 4], cv[2_bi]);
	store32(&bytes_out[3 * 4], cv[3_bi]);
	store32(&bytes_out[4 * 4], cv[4_bi]);
	store32(&bytes_out[5 * 4], cv[5_bi]);
	store32(&bytes_out[6 * 4], cv[6_bi]);
	store32(&bytes_out[7 * 4], cv[7_bi]);
}

} // namespace blake3
