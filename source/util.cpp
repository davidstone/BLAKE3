export module blake3.util;

import blake3.constants;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

namespace blake3 {

constexpr auto store32 = [](std::uint32_t const w) -> containers::array<std::byte, 4_bi> {
	return containers::array{
		std::byte(w >> 0),
		std::byte(w >> 8),
		std::byte(w >> 16),
		std::byte(w >> 24),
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
