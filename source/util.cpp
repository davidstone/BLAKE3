export module blake3.util;

import blake3.constants;

import bounded;
import containers;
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

export inline auto store_cv_words(std::uint8_t * __restrict bytes_out, cv_t const & cv) -> void {
	for (auto const n : containers::integer_range(8_bi)) {
		store32(bytes_out + 4_bi * n, cv[n]);
	}
}

} // namespace blake3
