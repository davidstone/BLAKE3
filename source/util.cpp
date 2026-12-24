export module blake3.util;

import blake3.constants;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

namespace blake3 {

export inline auto load32(void const * src) -> std::uint32_t {
	std::uint8_t const * p = static_cast<std::uint8_t const *>(src);
	return
		(static_cast<std::uint32_t>(p[0]) << 0) |
		(static_cast<std::uint32_t>(p[1]) << 8) |
		(static_cast<std::uint32_t>(p[2]) << 16) |
		(static_cast<std::uint32_t>(p[3]) << 24);
}

constexpr auto store32 = [](std::uint32_t const w) -> containers::array<std::uint8_t, 4_bi> {
	return containers::array{
		std::uint8_t(w >> 0),
		std::uint8_t(w >> 8),
		std::uint8_t(w >> 16),
		std::uint8_t(w >> 24),
	};
};

export constexpr auto store_cv_words(cv_t const cv) -> cv_bytes_t {
	// This is equivalent to
	#if 0
		return containers::to_array(containers::join(containers::transform(
			cv,
			store32
		)));
	#endif
	// except that currently does not optimize well
	auto result = cv_bytes_t();
	auto out = containers::data(result);
	for (auto const value : cv) {
		out = containers::uninitialized_copy_no_overlap(store32(value), out);
	}
	return result;
}

} // namespace blake3
