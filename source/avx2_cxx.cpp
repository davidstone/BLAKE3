module;

#include <blake3/platform.h>

#if defined(BLAKE3_IS_X86)

#include <immintrin.h>

#endif

export module blake3.avx2_cxx;

#if defined(BLAKE3_IS_X86)

import blake3.constants;
import blake3.sse41_cxx;

import bounded;
import containers;
import std_module;

#pragma clang attribute push(__attribute__((target("avx2"))), apply_to = function)

using namespace bounded::literal;

namespace blake3 {

constexpr auto degree = 8;

__m256i loadu(std::uint8_t const src[32]) {
	return _mm256_loadu_si256(reinterpret_cast<__m256i const *>(src));
}

void storeu(__m256i src, std::uint8_t dest[16]) {
	_mm256_storeu_si256(reinterpret_cast<__m256i *>(dest), src);
}

__m256i addv(__m256i a, __m256i b) {
	return _mm256_add_epi32(a, b);
}

// Note that clang-format doesn't like the name "xor" for some reason.
__m256i xorv(__m256i a, __m256i b) {
	return _mm256_xor_si256(a, b);
}

__m256i set1(std::uint32_t x) {
	return _mm256_set1_epi32(static_cast<std::int32_t>(x));
}

__m256i rot16(__m256i x) {
	return _mm256_shuffle_epi8(
		x,
		_mm256_set_epi8(
			13,
			12,
			15,
			14,
			9,
			8,
			11,
			10,
			5,
			4,
			7,
			6,
			1,
			0,
			3,
			2,
			13,
			12,
			15,
			14,
			9,
			8,
			11,
			10,
			5,
			4,
			7,
			6,
			1,
			0,
			3,
			2
		)
	);
}

__m256i rot12(__m256i x) {
	return _mm256_or_si256(_mm256_srli_epi32(x, 12), _mm256_slli_epi32(x, 32 - 12));
}

__m256i rot8(__m256i x) {
	return _mm256_shuffle_epi8(
		x,
		_mm256_set_epi8(
			12,
			15,
			14,
			13,
			8,
			11,
			10,
			9,
			4,
			7,
			6,
			5,
			0,
			3,
			2,
			1,
			12,
			15,
			14,
			13,
			8,
			11,
			10,
			9,
			4,
			7,
			6,
			5,
			0,
			3,
			2,
			1
		)
	);
}

__m256i rot7(__m256i x) {
	return _mm256_or_si256(_mm256_srli_epi32(x, 7), _mm256_slli_epi32(x, 32 - 7));
}

[[gnu::always_inline]] auto round_fn(
	__m256i v[16],
	__m256i m[16],
	bounded::integer<0, 6> const r
) -> void {
	auto const & schedule = message_schedule[r];
	v[0] = addv(v[0], m[static_cast<std::size_t>(schedule[0_bi])]);
	v[1] = addv(v[1], m[static_cast<std::size_t>(schedule[2_bi])]);
	v[2] = addv(v[2], m[static_cast<std::size_t>(schedule[4_bi])]);
	v[3] = addv(v[3], m[static_cast<std::size_t>(schedule[6_bi])]);
	v[0] = addv(v[0], v[4]);
	v[1] = addv(v[1], v[5]);
	v[2] = addv(v[2], v[6]);
	v[3] = addv(v[3], v[7]);
	v[12] = xorv(v[12], v[0]);
	v[13] = xorv(v[13], v[1]);
	v[14] = xorv(v[14], v[2]);
	v[15] = xorv(v[15], v[3]);
	v[12] = rot16(v[12]);
	v[13] = rot16(v[13]);
	v[14] = rot16(v[14]);
	v[15] = rot16(v[15]);
	v[8] = addv(v[8], v[12]);
	v[9] = addv(v[9], v[13]);
	v[10] = addv(v[10], v[14]);
	v[11] = addv(v[11], v[15]);
	v[4] = xorv(v[4], v[8]);
	v[5] = xorv(v[5], v[9]);
	v[6] = xorv(v[6], v[10]);
	v[7] = xorv(v[7], v[11]);
	v[4] = rot12(v[4]);
	v[5] = rot12(v[5]);
	v[6] = rot12(v[6]);
	v[7] = rot12(v[7]);
	v[0] = addv(v[0], m[static_cast<std::size_t>(schedule[1_bi])]);
	v[1] = addv(v[1], m[static_cast<std::size_t>(schedule[3_bi])]);
	v[2] = addv(v[2], m[static_cast<std::size_t>(schedule[5_bi])]);
	v[3] = addv(v[3], m[static_cast<std::size_t>(schedule[7_bi])]);
	v[0] = addv(v[0], v[4]);
	v[1] = addv(v[1], v[5]);
	v[2] = addv(v[2], v[6]);
	v[3] = addv(v[3], v[7]);
	v[12] = xorv(v[12], v[0]);
	v[13] = xorv(v[13], v[1]);
	v[14] = xorv(v[14], v[2]);
	v[15] = xorv(v[15], v[3]);
	v[12] = rot8(v[12]);
	v[13] = rot8(v[13]);
	v[14] = rot8(v[14]);
	v[15] = rot8(v[15]);
	v[8] = addv(v[8], v[12]);
	v[9] = addv(v[9], v[13]);
	v[10] = addv(v[10], v[14]);
	v[11] = addv(v[11], v[15]);
	v[4] = xorv(v[4], v[8]);
	v[5] = xorv(v[5], v[9]);
	v[6] = xorv(v[6], v[10]);
	v[7] = xorv(v[7], v[11]);
	v[4] = rot7(v[4]);
	v[5] = rot7(v[5]);
	v[6] = rot7(v[6]);
	v[7] = rot7(v[7]);

	v[0] = addv(v[0], m[static_cast<std::size_t>(schedule[8_bi])]);
	v[1] = addv(v[1], m[static_cast<std::size_t>(schedule[10_bi])]);
	v[2] = addv(v[2], m[static_cast<std::size_t>(schedule[12_bi])]);
	v[3] = addv(v[3], m[static_cast<std::size_t>(schedule[14_bi])]);
	v[0] = addv(v[0], v[5]);
	v[1] = addv(v[1], v[6]);
	v[2] = addv(v[2], v[7]);
	v[3] = addv(v[3], v[4]);
	v[15] = xorv(v[15], v[0]);
	v[12] = xorv(v[12], v[1]);
	v[13] = xorv(v[13], v[2]);
	v[14] = xorv(v[14], v[3]);
	v[15] = rot16(v[15]);
	v[12] = rot16(v[12]);
	v[13] = rot16(v[13]);
	v[14] = rot16(v[14]);
	v[10] = addv(v[10], v[15]);
	v[11] = addv(v[11], v[12]);
	v[8] = addv(v[8], v[13]);
	v[9] = addv(v[9], v[14]);
	v[5] = xorv(v[5], v[10]);
	v[6] = xorv(v[6], v[11]);
	v[7] = xorv(v[7], v[8]);
	v[4] = xorv(v[4], v[9]);
	v[5] = rot12(v[5]);
	v[6] = rot12(v[6]);
	v[7] = rot12(v[7]);
	v[4] = rot12(v[4]);
	v[0] = addv(v[0], m[static_cast<std::size_t>(schedule[9_bi])]);
	v[1] = addv(v[1], m[static_cast<std::size_t>(schedule[11_bi])]);
	v[2] = addv(v[2], m[static_cast<std::size_t>(schedule[13_bi])]);
	v[3] = addv(v[3], m[static_cast<std::size_t>(schedule[15_bi])]);
	v[0] = addv(v[0], v[5]);
	v[1] = addv(v[1], v[6]);
	v[2] = addv(v[2], v[7]);
	v[3] = addv(v[3], v[4]);
	v[15] = xorv(v[15], v[0]);
	v[12] = xorv(v[12], v[1]);
	v[13] = xorv(v[13], v[2]);
	v[14] = xorv(v[14], v[3]);
	v[15] = rot8(v[15]);
	v[12] = rot8(v[12]);
	v[13] = rot8(v[13]);
	v[14] = rot8(v[14]);
	v[10] = addv(v[10], v[15]);
	v[11] = addv(v[11], v[12]);
	v[8] = addv(v[8], v[13]);
	v[9] = addv(v[9], v[14]);
	v[5] = xorv(v[5], v[10]);
	v[6] = xorv(v[6], v[11]);
	v[7] = xorv(v[7], v[8]);
	v[4] = xorv(v[4], v[9]);
	v[5] = rot7(v[5]);
	v[6] = rot7(v[6]);
	v[7] = rot7(v[7]);
	v[4] = rot7(v[4]);
}

void transpose_vecs(__m256i vecs[degree]) {
	// Interleave 32-bit lanes. The low unpack is lanes 00/11/44/55, and the high
	// is 22/33/66/77.
	__m256i ab_0145 = _mm256_unpacklo_epi32(vecs[0], vecs[1]);
	__m256i ab_2367 = _mm256_unpackhi_epi32(vecs[0], vecs[1]);
	__m256i cd_0145 = _mm256_unpacklo_epi32(vecs[2], vecs[3]);
	__m256i cd_2367 = _mm256_unpackhi_epi32(vecs[2], vecs[3]);
	__m256i ef_0145 = _mm256_unpacklo_epi32(vecs[4], vecs[5]);
	__m256i ef_2367 = _mm256_unpackhi_epi32(vecs[4], vecs[5]);
	__m256i gh_0145 = _mm256_unpacklo_epi32(vecs[6], vecs[7]);
	__m256i gh_2367 = _mm256_unpackhi_epi32(vecs[6], vecs[7]);

	// Interleave 64-bit lanes. The low unpack is lanes 00/22 and the high is
	// 11/33.
	__m256i abcd_04 = _mm256_unpacklo_epi64(ab_0145, cd_0145);
	__m256i abcd_15 = _mm256_unpackhi_epi64(ab_0145, cd_0145);
	__m256i abcd_26 = _mm256_unpacklo_epi64(ab_2367, cd_2367);
	__m256i abcd_37 = _mm256_unpackhi_epi64(ab_2367, cd_2367);
	__m256i efgh_04 = _mm256_unpacklo_epi64(ef_0145, gh_0145);
	__m256i efgh_15 = _mm256_unpackhi_epi64(ef_0145, gh_0145);
	__m256i efgh_26 = _mm256_unpacklo_epi64(ef_2367, gh_2367);
	__m256i efgh_37 = _mm256_unpackhi_epi64(ef_2367, gh_2367);

	// Interleave 128-bit lanes.
	vecs[0] = _mm256_permute2x128_si256(abcd_04, efgh_04, 0x20);
	vecs[1] = _mm256_permute2x128_si256(abcd_15, efgh_15, 0x20);
	vecs[2] = _mm256_permute2x128_si256(abcd_26, efgh_26, 0x20);
	vecs[3] = _mm256_permute2x128_si256(abcd_37, efgh_37, 0x20);
	vecs[4] = _mm256_permute2x128_si256(abcd_04, efgh_04, 0x31);
	vecs[5] = _mm256_permute2x128_si256(abcd_15, efgh_15, 0x31);
	vecs[6] = _mm256_permute2x128_si256(abcd_26, efgh_26, 0x31);
	vecs[7] = _mm256_permute2x128_si256(abcd_37, efgh_37, 0x31);
}

void transpose_msg_vecs(
	std::uint8_t const * const * inputs,
	std::size_t block_offset,
	__m256i out[16]
) {
	out[0] = loadu(&inputs[0][block_offset + 0 * sizeof(__m256i)]);
	out[1] = loadu(&inputs[1][block_offset + 0 * sizeof(__m256i)]);
	out[2] = loadu(&inputs[2][block_offset + 0 * sizeof(__m256i)]);
	out[3] = loadu(&inputs[3][block_offset + 0 * sizeof(__m256i)]);
	out[4] = loadu(&inputs[4][block_offset + 0 * sizeof(__m256i)]);
	out[5] = loadu(&inputs[5][block_offset + 0 * sizeof(__m256i)]);
	out[6] = loadu(&inputs[6][block_offset + 0 * sizeof(__m256i)]);
	out[7] = loadu(&inputs[7][block_offset + 0 * sizeof(__m256i)]);
	out[8] = loadu(&inputs[0][block_offset + 1 * sizeof(__m256i)]);
	out[9] = loadu(&inputs[1][block_offset + 1 * sizeof(__m256i)]);
	out[10] = loadu(&inputs[2][block_offset + 1 * sizeof(__m256i)]);
	out[11] = loadu(&inputs[3][block_offset + 1 * sizeof(__m256i)]);
	out[12] = loadu(&inputs[4][block_offset + 1 * sizeof(__m256i)]);
	out[13] = loadu(&inputs[5][block_offset + 1 * sizeof(__m256i)]);
	out[14] = loadu(&inputs[6][block_offset + 1 * sizeof(__m256i)]);
	out[15] = loadu(&inputs[7][block_offset + 1 * sizeof(__m256i)]);
	for (std::size_t i = 0; i < 8; ++i) {
		_mm_prefetch(static_cast<void const *>(&inputs[i][block_offset + 256]), _MM_HINT_T0);
	}
	transpose_vecs(&out[0]);
	transpose_vecs(&out[8]);
}

void load_counters(
	std::uint64_t counter,
	bool increment_counter,
	__m256i * out_lo,
	__m256i * out_hi
) {
	__m256i const mask = _mm256_set1_epi32(-static_cast<std::int32_t>(increment_counter));
	__m256i const add0 = _mm256_set_epi32(7, 6, 5, 4, 3, 2, 1, 0);
	__m256i const add1 = _mm256_and_si256(mask, add0);
	__m256i l = _mm256_add_epi32(_mm256_set1_epi32(static_cast<std::int32_t>(counter)), add1);
	__m256i carry = _mm256_cmpgt_epi32(
		_mm256_xor_si256(add1, _mm256_set1_epi32(static_cast<int>(0x80000000))),
		_mm256_xor_si256(l, _mm256_set1_epi32(static_cast<int>(0x80000000)))
	);
	__m256i h = _mm256_sub_epi32(_mm256_set1_epi32(static_cast<std::int32_t>(counter >> 32)), carry);
	*out_lo = l;
	*out_hi = h;
}

void hash8_avx2(
	std::uint8_t const * const * inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
) {
	__m256i h_vecs[8] = {
		set1(key[0_bi]),
		set1(key[1_bi]),
		set1(key[2_bi]),
		set1(key[3_bi]),
		set1(key[4_bi]),
		set1(key[5_bi]),
		set1(key[6_bi]),
		set1(key[7_bi]),
	};
	__m256i counter_low_vec, counter_high_vec;
	load_counters(counter, increment_counter, &counter_low_vec, &counter_high_vec);
	std::uint8_t block_flags = flags | flags_start;

	for (auto const block : containers::integer_range(blocks)) {
		if (block + 1_bi == blocks) {
			block_flags |= flags_end;
		}
		__m256i block_len_vec = set1(block_length);
		__m256i block_flags_vec = set1(block_flags);
		__m256i msg_vecs[16];
		transpose_msg_vecs(inputs, std::size_t(block) * block_length, msg_vecs);

		__m256i v[16] = {
			h_vecs[0],
			h_vecs[1],
			h_vecs[2],
			h_vecs[3],
			h_vecs[4],
			h_vecs[5],
			h_vecs[6],
			h_vecs[7],
			set1(iv[0_bi]),
			set1(iv[1_bi]),
			set1(iv[2_bi]),
			set1(iv[3_bi]),
			counter_low_vec,
			counter_high_vec,
			block_len_vec,
			block_flags_vec,
		};
		round_fn(v, msg_vecs, 0_bi);
		round_fn(v, msg_vecs, 1_bi);
		round_fn(v, msg_vecs, 2_bi);
		round_fn(v, msg_vecs, 3_bi);
		round_fn(v, msg_vecs, 4_bi);
		round_fn(v, msg_vecs, 5_bi);
		round_fn(v, msg_vecs, 6_bi);
		h_vecs[0] = xorv(v[0], v[8]);
		h_vecs[1] = xorv(v[1], v[9]);
		h_vecs[2] = xorv(v[2], v[10]);
		h_vecs[3] = xorv(v[3], v[11]);
		h_vecs[4] = xorv(v[4], v[12]);
		h_vecs[5] = xorv(v[5], v[13]);
		h_vecs[6] = xorv(v[6], v[14]);
		h_vecs[7] = xorv(v[7], v[15]);

		block_flags = flags;
	}

	transpose_vecs(h_vecs);
	storeu(h_vecs[0], &out[0 * sizeof(__m256i)]);
	storeu(h_vecs[1], &out[1 * sizeof(__m256i)]);
	storeu(h_vecs[2], &out[2 * sizeof(__m256i)]);
	storeu(h_vecs[3], &out[3 * sizeof(__m256i)]);
	storeu(h_vecs[4], &out[4 * sizeof(__m256i)]);
	storeu(h_vecs[5], &out[5 * sizeof(__m256i)]);
	storeu(h_vecs[6], &out[6 * sizeof(__m256i)]);
	storeu(h_vecs[7], &out[7 * sizeof(__m256i)]);
}

export void hash_many_avx2_cxx(
	containers::span<std::uint8_t const * const> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
) {
	auto inputs_ptr = containers::data(inputs);
	auto num_inputs = containers::size(inputs);
	while (num_inputs >= degree) {
		hash8_avx2(
			inputs_ptr,
			blocks,
			key,
			counter,
			increment_counter,
			flags,
			flags_start,
			flags_end,
			out
		);
		if (increment_counter) {
			counter += degree;
		}
		inputs_ptr += degree;
		num_inputs -= degree;
		out = &out[degree * output_length];
	}
	hash_many_sse41_cxx(
		containers::span(inputs_ptr, num_inputs),
		blocks,
		key,
		counter,
		increment_counter,
		flags,
		flags_start,
		flags_end,
		out
	);
}

} // namespace blake3

#pragma clang attribute pop
#endif
