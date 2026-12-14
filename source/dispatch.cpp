module;

#include <blake3/platform.h>

export module blake3.dispatch;

import blake3.avx2_cxx;
import blake3.avx512_cxx;
import blake3.constants;
import blake3.get_cpu_features;
import blake3.portable;
import blake3.sse2_cxx;
import blake3.sse41_cxx;
import blake3.x86_asm;

import std_module;

namespace blake3 {

#if defined(BLAKE3_USE_ASM)
constexpr auto hash_many_avx512 = blake3_hash_many_avx512_asm;
constexpr auto hash_many_avx2 = blake3_hash_many_avx2_asm;
constexpr auto hash_many_sse41 = blake3_hash_many_sse41_asm;
constexpr auto hash_many_sse2 = blake3_hash_many_sse2_asm;

constexpr auto compress_in_place_avx512 = blake3_compress_in_place_avx512_asm;
constexpr auto compress_in_place_sse41 = blake3_compress_in_place_sse41_asm;
constexpr auto compress_in_place_sse2 = blake3_compress_in_place_sse2_asm;

constexpr auto compress_xof_avx512 = blake3_compress_xof_avx512_asm;
constexpr auto compress_xof_sse41 = blake3_compress_xof_sse41_asm;
constexpr auto compress_xof_sse2 = blake3_compress_xof_sse2_asm;

constexpr auto xof_many_avx512 = blake3_xof_many_avx512_asm;

#elif defined(BLAKE3_IS_X86)
constexpr auto hash_many_avx512 = hash_many_avx512_cxx;
constexpr auto hash_many_avx2 = hash_many_avx2_cxx;
constexpr auto hash_many_sse41 = hash_many_sse41_cxx;
constexpr auto hash_many_sse2 = hash_many_sse2_cxx;

constexpr auto compress_in_place_avx512 = compress_in_place_avx512_cxx;
constexpr auto compress_in_place_sse41 = compress_in_place_sse41_cxx;
constexpr auto compress_in_place_sse2 = compress_in_place_sse2_cxx;

constexpr auto compress_xof_avx512 = compress_xof_avx512_cxx;
constexpr auto compress_xof_sse41 = compress_xof_sse41_cxx;
constexpr auto compress_xof_sse2 = compress_xof_sse2_cxx;

constexpr auto xof_many_avx512 = xof_many_avx512_cxx;
#endif

export auto hash_many(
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
) -> void {
	auto call = [&](auto const function) {
		function(
			inputs,
			num_inputs,
			blocks,
			key,
			counter,
			increment_counter,
			flags,
			flags_start,
			flags_end,
			out
		);
	};
#if defined(BLAKE3_IS_X86)
	auto const features = get_cpu_features();
	if ((features & AVX512F) and (features & AVX512VL)) {
		call(hash_many_avx512);
	} else if (features & AVX2) {
		call(hash_many_avx2);
	} else if (features & SSE41) {
		call(hash_many_sse41);
	} else if (features & SSE2) {
		call(hash_many_sse2);
	} else {
		call(hash_many_portable);
	}
#elif defined __ARM_NEON
	call(hash_many_neon);
#else
	call(hash_many_portable);
#endif
}

export auto compress_in_place(
	std::uint32_t cv[8],
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> void {
	auto call = [&](auto const function) { function(cv, block, block_len, counter, flags); };
#if defined(BLAKE3_IS_X86)
	auto const features = get_cpu_features();
	if (features & AVX512VL) {
		call(compress_in_place_avx512);
	} else if (features & SSE41) {
		call(compress_in_place_sse41);
	} else if (features & SSE2) {
		call(compress_in_place_sse2);
	} else {
		call(compress_in_place_portable);
	}
#else
	call(compress_in_place_portable);
#endif
}

export auto compress_xof(
	std::uint32_t const cv[8],
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
) -> void {
	auto call = [&](auto const function) {
		function(cv, block, block_len, counter, flags, out);
	};
#if defined(BLAKE3_IS_X86)
	auto const features = get_cpu_features();
	if (features & AVX512VL) {
		call(compress_xof_avx512);
	} else if (features & SSE41) {
		call(compress_xof_sse41);
	} else if (features & SSE2) {
		call(compress_xof_sse2);
	} else {
		call(compress_xof_portable);
	}
#endif
	call(compress_xof_portable);
}

export auto xof_many(
	std::uint32_t const cv[8],
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64],
	std::size_t outblocks
) -> void {
#if defined(BLAKE3_IS_X86) and !defined(_WIN32) && !defined(__CYGWIN__)
	if (outblocks == 0) {
		// The current assembly implementation always outputs at least 1 block.
		return;
	}
	auto const features = get_cpu_features();
	if (features & AVX512VL) {
		xof_many_avx512(cv, block, block_len, counter, flags, out, outblocks);
		return;
	}
#endif
	for (std::size_t i = 0; i < outblocks; ++i) {
		compress_xof(cv, block, block_len, counter + i, flags, out + 64 * i);
	}
}

} // namespace blake3
