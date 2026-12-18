module;

#include <blake3/platform.h>

#if defined BLAKE3_USE_ASM

import blake3.constants;

import bounded;
import containers;
import std_module;

extern "C" void blake3_hash_many_sse2_asm(
	std::uint8_t const * const * inputs,
	std::size_t num_inputs,
	std::size_t blocks,
	std::uint32_t const key[8],
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
);
extern "C" void blake3_hash_many_sse41_asm(
	std::uint8_t const * const * inputs,
	std::size_t num_inputs,
	std::size_t blocks,
	std::uint32_t const key[8],
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
);
extern "C" void blake3_hash_many_avx2_asm(
	std::uint8_t const * const * inputs,
	std::size_t num_inputs,
	std::size_t blocks,
	std::uint32_t const key[8],
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
);
extern "C" void blake3_hash_many_avx512_asm(
	std::uint8_t const * const * inputs,
	std::size_t num_inputs,
	std::size_t blocks,
	std::uint32_t const key[8],
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
);

extern "C" void blake3_compress_in_place_sse41_asm(
	std::uint32_t cv[8],
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
);
extern "C" void blake3_compress_in_place_sse2_asm(
	std::uint32_t cv[8],
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
);
extern "C" void blake3_compress_in_place_avx512_asm(
	std::uint32_t cv[8],
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
);

extern "C" void blake3_compress_xof_sse2_asm(
	std::uint32_t const cv[8],
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
);
extern "C" void blake3_compress_xof_sse41_asm(
	std::uint32_t const cv[8],
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
);
extern "C" void blake3_compress_xof_avx512_asm(
	std::uint32_t const cv[8],
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
);

extern "C" void blake3_xof_many_avx512_asm(
	std::uint32_t const cv[8],
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t * out,
	std::size_t outblocks
);

#endif // BLAKE3_USE_ASM

export module blake3.x86_asm;

#if defined BLAKE3_USE_ASM

namespace blake3 {

export inline auto hash_many_sse2_asm(
	containers::span<std::uint8_t const * const> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
) -> void {
	::blake3_hash_many_sse2_asm(
		containers::data(inputs),
		std::size_t(containers::size(inputs)),
		std::size_t(blocks),
		containers::data(key),
		counter,
		increment_counter,
		flags,
		flags_start,
		flags_end,
		out
	);
}
export inline auto hash_many_sse41_asm(
	containers::span<std::uint8_t const * const> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
) -> void {
	::blake3_hash_many_sse41_asm(
		containers::data(inputs),
		std::size_t(containers::size(inputs)),
		std::size_t(blocks),
		containers::data(key),
		counter,
		increment_counter,
		flags,
		flags_start,
		flags_end,
		out
	);
}
export inline auto hash_many_avx2_asm(
	containers::span<std::uint8_t const * const> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
) -> void {
	::blake3_hash_many_avx2_asm(
		containers::data(inputs),
		std::size_t(containers::size(inputs)),
		std::size_t(blocks),
		containers::data(key),
		counter,
		increment_counter,
		flags,
		flags_start,
		flags_end,
		out
	);
}
export inline auto hash_many_avx512_asm(
	containers::span<std::uint8_t const * const> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
) -> void {
	::blake3_hash_many_avx512_asm(
		containers::data(inputs),
		std::size_t(containers::size(inputs)),
		std::size_t(blocks),
		containers::data(key),
		counter,
		increment_counter,
		flags,
		flags_start,
		flags_end,
		out
	);
}

export inline auto compress_in_place_sse41_asm(
	cv_t & cv,
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> void {
	::blake3_compress_in_place_sse41_asm(containers::data(cv), block, block_len, counter, flags);
}
export inline auto compress_in_place_sse2_asm(
	cv_t & cv,
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> void {
	::blake3_compress_in_place_sse2_asm(containers::data(cv), block, block_len, counter, flags);
}
export inline auto compress_in_place_avx512_asm(
	cv_t & cv,
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> void {
	::blake3_compress_in_place_avx512_asm(containers::data(cv), block, block_len, counter, flags);
}

export inline auto compress_xof_sse2_asm(
	cv_t const & cv,
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
) -> void {
	::blake3_compress_xof_sse2_asm(containers::data(cv), block, block_len, counter, flags, out);
}
export inline auto compress_xof_sse41_asm(
	cv_t const & cv,
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
) -> void {
	::blake3_compress_xof_sse41_asm(containers::data(cv), block, block_len, counter, flags, out);
}
export inline auto compress_xof_avx512_asm(
	cv_t const & cv,
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
) -> void {
	::blake3_compress_xof_avx512_asm(containers::data(cv), block, block_len, counter, flags, out);
}

export inline auto xof_many_avx512_asm(
	cv_t const & cv,
	std::uint8_t const * block,
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t * out,
	std::size_t outblocks
) -> void {
	::blake3_xof_many_avx512_asm(
		containers::data(cv),
		block,
		block_len,
		counter,
		flags,
		out,
		outblocks
	);
}

} // namespace blake3

#endif // BLAKE3_USE_ASM
