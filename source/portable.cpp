export module blake3.portable;

import blake3.constants;
import blake3.simd_degree;
import blake3.util;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

namespace blake3 {

constexpr auto counter_low(std::uint64_t counter) -> std::uint32_t {
	return static_cast<std::uint32_t>(counter);
}

constexpr auto counter_high(std::uint64_t counter) -> std::uint32_t {
	return static_cast<std::uint32_t>(counter >> 32);
}

template<int lanes>
using vec = std::uint32_t [[clang::ext_vector_type(lanes)]];

using shift_t = bounded::integer<7, 16>;

template<int lanes>
constexpr auto rotr(vec<lanes> const x, shift_t const shift) -> vec<lanes> {
	return (x >> std::uint32_t(shift)) | (x << std::uint32_t(32_bi - shift));
}

template<int lanes>
constexpr auto byteswap(vec<lanes> const x) -> vec<lanes> {
	return
		((x & 0xFFU) << 24) |
		((x & 0xFF00U) << 8) |
		((x >> 8) & 0xFF00U) |
		(x >> 24);
}

template<bounded::constant_integer Size>
auto load_words(containers::span<std::uint8_t const, Size> const source) {
	using result_t = vec<int(containers::size(source) / bounded::size_of<std::uint32_t>)>;
	auto const result = containers::indirect_bit_cast<result_t>(source);
	if constexpr (std::endian::native == std::endian::big) {
		return byteswap(result);
	} else {
		return result;
	}
}

template<int lanes>
using bytes_for_vec = containers::span<
	std::uint8_t,
	bounded::constant_t<bounded::normalize<lanes * sizeof(std::uint32_t)>>
>;

template<int lanes>
auto store_words(bytes_for_vec<lanes> const destination, vec<lanes> value) -> void {
	if constexpr (std::endian::native == std::endian::big) {
		value = byteswap(value);
	}
	containers::uninitialized_copy_no_overlap(
		containers::span(reinterpret_cast<std::uint8_t const *>(std::addressof(value)), bounded::size_of<vec<lanes>>),
		containers::begin(destination)
	);
}

template<int lanes>
constexpr auto slice(vec<lanes> const x, auto const offset, auto const count) {
	constexpr auto [...indexes] = bounded::index_sequence_struct(count);
	return __builtin_shufflevector(x, x, int(offset + indexes)...);
}

// Split `a` and `b` into spans of `span` elements. Within each span, interleave
// groups of `size` elements from the low (`half == 0`) or high (`half == 1`)
// halves of `a` and `b`. With a span of 4 elements, these are the shuffles that
// every SIMD instruction set has for 128-bit vectors, applied to each 128-bit
// part of a wider vector.
template<int lanes>
constexpr auto unpack(
	vec<lanes> const a,
	vec<lanes> const b,
	auto const span,
	auto const size,
	auto const half
) -> vec<lanes> {
	constexpr auto source = [=](bounded::integer<0, lanes - 1> const index) {
		auto const group = index % span / size;
		return
			index / span * span +
			half * (span / 2_bi) +
			group / 2_bi * size +
			index % size +
			group % 2_bi * bounded::constant<lanes>;
	};
	constexpr auto [...indexes] = bounded::index_sequence_struct(bounded::constant<lanes>);
	return __builtin_shufflevector(a, b, int(source(indexes))...);
}

// First transpose each 4x4 block of words in place, then transpose the blocks.
// Every shuffle stays within a 128-bit part of the vector, except for the
// shuffles that move whole 128-bit parts.
constexpr auto transpose(auto & rows) -> void {
	constexpr auto lanes = containers::size(rows);
	static_assert(lanes % 4_bi == 0_bi);
	constexpr auto blocks = lanes / 4_bi;
	for (auto const group : containers::integer_range(blocks)) {
		auto const first = group * 4_bi;
		auto const t0 = unpack(rows[first], rows[first + 1_bi], 4_bi, 1_bi, 0_bi);
		auto const t1 = unpack(rows[first], rows[first + 1_bi], 4_bi, 1_bi, 1_bi);
		auto const t2 = unpack(rows[first + 2_bi], rows[first + 3_bi], 4_bi, 1_bi, 0_bi);
		auto const t3 = unpack(rows[first + 2_bi], rows[first + 3_bi], 4_bi, 1_bi, 1_bi);
		rows[first] = unpack(t0, t2, 4_bi, 2_bi, 0_bi);
		rows[first + 1_bi] = unpack(t0, t2, 4_bi, 2_bi, 1_bi);
		rows[first + 2_bi] = unpack(t1, t3, 4_bi, 2_bi, 0_bi);
		rows[first + 3_bi] = unpack(t1, t3, 4_bi, 2_bi, 1_bi);
	}
	// Each pass is a perfect shuffle of the rows that share a position within
	// their group of 4. log2(blocks) passes transpose the blocks.
	if constexpr (blocks > 1_bi) {
		for (auto _ : containers::integer_range(bounded::log(blocks, 2_bi))) {
			auto const previous = rows;
			for (auto const index : containers::integer_range(lanes / 2_bi)) {
				auto const row = index % 4_bi;
				auto const group = index / 4_bi;
				auto const low = previous[4_bi * group + row];
				auto const high = previous[4_bi * (group + blocks / 2_bi) + row];
				rows[4_bi * (2_bi * group) + row] = unpack(low, high, lanes, 4_bi, 0_bi);
				rows[4_bi * (2_bi * group + 1_bi) + row] = unpack(low, high, lanes, 4_bi, 1_bi);
			}
		}
	}
}

template<typename T>
using state_t = containers::array<T, 16_bi>;

template<typename T>
using message_t = containers::array<T, 16_bi>;

// The G function on vectors of words. With one state, the vectors are the rows
// of the state. With many states, each element is from a different state.
template<int lanes>
[[gnu::always_inline]] inline auto g(
	vec<lanes> & a,
	vec<lanes> & b,
	vec<lanes> & c,
	vec<lanes> & d,
	vec<lanes> const x,
	vec<lanes> const y
) -> void {
	auto impl = [&](vec<lanes> const message, shift_t const d_shift, shift_t const b_shift) {
		a = a + message + b;
		d = rotr(d ^ a, d_shift);
		// LLVM rewrites `rotate(x ^ y)` as `rotate(x) ^ rotate(y)`. That can be
		// good if it allows merging with another rotate (when we have
		// `x = rotate(w)` earlier in the code, for instance), but it's a
		// pessimization here because `x` is also used elsewhere, so the earlier
		// rotate can't go away. This means LLVM emits an extra shuffle on x86
		// targets that implement the rotate with `pshufb` (SSSE3 and AVX2, but
		// not AVX512). https://github.com/llvm/llvm-project/issues/255793
		#if defined(__SSE2__)
			asm("" : "+v"(d));
		#endif
		c = c + d;
		b = rotr(b ^ c, b_shift);
	};
	impl(x, 16_bi, 12_bi);
	impl(y, 8_bi, 7_bi);
}

// `T` is a vector of words from independent inputs. A column step has
// `step == 0` and a diagonal step has `step == 1`
template<typename T>
[[gnu::always_inline]] inline auto mix(
	state_t<T> & state,
	message_t<T> const & msg,
	containers::index_type<schedule_t> const round,
	bounded::integer<0, 1> const step
) -> void {
	auto word = [&](bounded::integer<0, 3> const function_index, bounded::integer<0, 3> const row) -> T & {
		return state[row * 4_bi + (function_index + step * row) % 4_bi];
	};
	auto const & schedule = message_schedule[round];
	for (auto const function_index : containers::integer_range(4_bi)) {
		auto const message_index = step * 8_bi + function_index * 2_bi;
		g(
			word(function_index, 0_bi),
			word(function_index, 1_bi),
			word(function_index, 2_bi),
			word(function_index, 3_bi),
			msg[schedule[message_index]],
			msg[schedule[message_index + 1_bi]]
		);
	}
}

using row_t = vec<4>;
using rows_t = containers::array<row_t, 4_bi>;

// Two halves rather than one vector of 16 words keeps every instruction at most
// 256 bits wide. On x86, any 512-bit instruction can lower the clock speed.
using block_words_t = containers::array<vec<8>, 2_bi>;

inline auto load_block_words(block_view const block) -> block_words_t {
	auto result = containers::indirect_bit_cast<block_words_t>(block);
	if constexpr (std::endian::native == std::endian::big) {
		for (auto & half : result) {
			half = byteswap(half);
		}
	}
	return result;
}

constexpr auto select_words(block_words_t const & block_words, auto const... indexes) {
	return __builtin_shufflevector(block_words[0_bi], block_words[1_bi], int(indexes)...);
}

// Each round uses the previous round's message words in this order
constexpr auto permute(auto const & block_words) -> block_words_t {
	constexpr auto [...indexes] = bounded::index_sequence_struct(8_bi);
	return block_words_t{
		__builtin_shufflevector(
			block_words[0_bi],
			block_words[1_bi],
			int(message_schedule[1_bi][indexes])...
		),
		__builtin_shufflevector(
			block_words[0_bi],
			block_words[1_bi],
			int(message_schedule[1_bi][indexes + 8_bi])...
		),
	};
}

// Rotating rows 0, 2, and 3 rather than rows 1, 2, and 3 leaves row 1, the last
// row computed by G, off the critical path. Lane `n` then mixes diagonal
// `(n + 3) % 4`, so the message words for the diagonals start at diagonal 3.
// See https://github.com/sneves/blake2-avx2/pull/4
inline auto round_fn_rows(rows_t & rows, block_words_t const & block_words) -> void {
	g(
		rows[0_bi],
		rows[1_bi],
		rows[2_bi],
		rows[3_bi],
		select_words(block_words, 0_bi, 2_bi, 4_bi, 6_bi),
		select_words(block_words, 1_bi, 3_bi, 5_bi, 7_bi)
	);
	rows[0_bi] = rows[0_bi].wxyz;
	rows[2_bi] = rows[2_bi].yzwx;
	rows[3_bi] = rows[3_bi].zwxy;
	g(
		rows[0_bi],
		rows[1_bi],
		rows[2_bi],
		rows[3_bi],
		select_words(block_words, 14_bi, 8_bi, 10_bi, 12_bi),
		select_words(block_words, 15_bi, 9_bi, 11_bi, 13_bi)
	);
	rows[0_bi] = rows[0_bi].yzwx;
	rows[2_bi] = rows[2_bi].wxyz;
	rows[3_bi] = rows[3_bi].zwxy;
}

[[gnu::always_inline]] inline auto compress_rows(
	cv_t const & cv,
	block_view const block,
	containers::count_type<block_t> const block_len,
	std::uint64_t const counter,
	std::uint8_t const flags
) -> rows_t {
	auto cv_rows = std::bit_cast<containers::array<row_t, 2_bi>>(cv);
	auto rows = rows_t{
		cv_rows[0_bi],
		cv_rows[1_bi],
		row_t{iv[0_bi], iv[1_bi], iv[2_bi], iv[3_bi]},
		row_t{
			counter_low(counter),
			counter_high(counter),
			static_cast<std::uint32_t>(block_len),
			static_cast<std::uint32_t>(flags)
		},
	};
	auto block_words = load_block_words(block);
	static constexpr auto rounds = bounded::index_sequence_struct(7_bi);
	template for (auto const round : rounds) {
		if (round != 0_bi) {
			block_words = permute(block_words);
		}
		round_fn_rows(rows, block_words);
	}
	return rows;
}

export auto compress_in_place(
	cv_t & cv,
	block_view const block,
	containers::count_type<block_t> const block_len,
	std::uint64_t const counter,
	std::uint8_t const flags
) -> void {
	auto const rows = compress_rows(cv, block, block_len, counter, flags);
	auto const result = containers::array<row_t, 2_bi>{
		rows[0_bi] ^ rows[2_bi],
		rows[1_bi] ^ rows[3_bi],
	};
	cv = std::bit_cast<cv_t>(result);
}

export auto compress_xof(
	cv_t const & cv,
	block_view const block,
	containers::count_type<block_t> const block_len,
	std::uint64_t const counter,
	std::uint8_t const flags
) -> block_t {
	auto const rows = compress_rows(cv, block, block_len, counter, flags);
	auto const cv_rows = std::bit_cast<containers::array<row_t, 2_bi>>(cv);
	auto result = block_t();
	auto store = [&](bounded::integer<0, 3> const index, row_t const row) {
		store_words(
			containers::span(containers::data(result) + index * bounded::size_of<row_t>, bounded::size_of<row_t>),
			rows[index] ^ row
		);
	};
	store(0_bi, rows[2_bi]);
	store(1_bi, rows[3_bi]);
	store(2_bi, cv_rows[0_bi]);
	store(3_bi, cv_rows[1_bi]);
	return result;
}

// Each vector holds the same word from `lanes` independent inputs, so each lane
// runs the plain scalar algorithm. The only shuffles that move words between
// lanes are the transposes of the message words in and the chaining values out.
// Returns message word `n` of every input in element `n` of the result
template<bounded::constant_integer Size>
auto load_transposed(
	containers::span<std::uint8_t const * const, Size> const inputs,
	bounded::integer<0, bounded::normalize<15_bi * block_length>> const offset
) {
	constexpr auto lanes = containers::size(inputs);
	static_assert(16_bi % lanes == 0_bi);
	auto result = message_t<vec<int(lanes)>>();
	for (auto const word_block : containers::integer_range(16_bi / lanes)) {
		auto const word_offset = word_block * lanes;
		auto rows = containers::to_array(containers::transform(
			inputs,
			[&](std::uint8_t const * const input) {
				return load_words(containers::span(
					input + offset + word_offset * 4_bi,
					lanes * bounded::size_of<std::uint32_t>
				));
			}
		));
		transpose(rows);
		for (auto const n : containers::integer_range(lanes)) {
			result[word_offset + n] = rows[n];
		}
	}
	return result;
}

template<int lanes>
auto transpose_cvs(
	containers::array<vec<lanes>, 8_bi> const & cvs
) -> containers::array<cv_bytes_t, bounded::constant<lanes>> {
	constexpr auto size = bounded::min(bounded::constant<lanes>, 8_bi);
	static constexpr auto lane_blocks = bounded::index_sequence_struct(bounded::constant<lanes> / size);
	auto result = containers::array<vec<int(size)>, bounded::constant<lanes>, 8_bi / size>();
	for (auto const word_block : containers::integer_range(8_bi / size)) {
		template for (constexpr auto lane_block : lane_blocks) {
			constexpr auto lane_offset = lane_block * size;
			auto rows = containers::array<vec<int(size)>, size>();
			for (auto const n : containers::integer_range(size)) {
				rows[n] = slice(cvs[word_block * size + n], lane_offset, size);
			}
			transpose(rows);
			for (auto const n : containers::integer_range(size)) {
				auto & row = rows[n];
				if constexpr (std::endian::native == std::endian::big) {
					row = byteswap(row);
				}
				result[lane_offset + n][word_block] = row;
			}
		}
	}
	return std::bit_cast<containers::array<cv_bytes_t, bounded::constant<lanes>>>(result);
}

auto counter_words(
	std::uint64_t const counter,
	bool const increment_counter,
	auto const lanes
) {
	using vector = vec<int(lanes)>;
	using vector64 = std::uint64_t [[clang::ext_vector_type(int(lanes))]];
	constexpr auto [...indexes] = bounded::index_sequence_struct(lanes);
	auto const counters = counter + (increment_counter ? vector64{std::uint64_t(indexes)...} : vector64(0));
	return containers::array{
		__builtin_convertvector(counters, vector),
		__builtin_convertvector(counters >> 32, vector),
	};
}

template<bounded::constant_integer Lanes>
auto hash_lanes(
	containers::span<std::uint8_t const * const, Lanes> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t const counter,
	bool const increment_counter,
	std::uint8_t const flags,
	std::uint8_t const flags_start,
	std::uint8_t const flags_end,
	containers::span<cv_bytes_t, Lanes> const out
) -> void {
	constexpr auto lanes = containers::size(out);
	using vector = vec<int(lanes)>;
	auto cvs = containers::to_array(containers::transform(key, bounded::construct<vector>));
	auto const counters = counter_words(counter, increment_counter, lanes);
	auto block_flags = static_cast<std::uint8_t>(flags | flags_start);
	for (auto const block : containers::integer_range(blocks)) {
		if (block + 1_bi == blocks) {
			block_flags |= flags_end;
		}
		auto const msg = load_transposed(inputs, block * block_length);
		auto state = state_t<vector>{
			cvs[0_bi],
			cvs[1_bi],
			cvs[2_bi],
			cvs[3_bi],
			cvs[4_bi],
			cvs[5_bi],
			cvs[6_bi],
			cvs[7_bi],
			vector(iv[0_bi]),
			vector(iv[1_bi]),
			vector(iv[2_bi]),
			vector(iv[3_bi]),
			counters[0_bi],
			counters[1_bi],
			vector(static_cast<std::uint32_t>(block_length)),
			vector(static_cast<std::uint32_t>(block_flags)),
		};
		for (auto const round : containers::integer_range(7_bi)) {
			mix(state, msg, round, 0_bi);
			mix(state, msg, round, 1_bi);
		}
		for (auto const n : containers::integer_range(8_bi)) {
			cvs[n] = state[n] ^ state[n + 8_bi];
		}
		block_flags = flags;
	}
	containers::uninitialized_copy_no_overlap(transpose_cvs(cvs), containers::begin(out));
}

auto hash_lanes(
	containers::span<std::uint8_t const * const, bounded::constant_t<1>> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t const counter,
	bool,
	std::uint8_t const flags,
	std::uint8_t const flags_start,
	std::uint8_t const flags_end,
	containers::span<cv_bytes_t, bounded::constant_t<1>> const out
) -> void {
	auto input = inputs[0_bi];
	auto cv = key;
	auto block_flags = static_cast<std::uint8_t>(flags | flags_start);
	for (auto const block : containers::integer_range(blocks)) {
		if (block + 1_bi == blocks) {
			block_flags |= flags_end;
		}
		compress_in_place(cv, block_view(input, block_length), block_length, counter, block_flags);
		input += block_length;
		block_flags = flags;
	}
	out[0_bi] = store_cv_words(cv);
}

export auto hash_many(
	containers::span<std::uint8_t const * const> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool const increment_counter,
	std::uint8_t const flags,
	std::uint8_t const flags_start,
	std::uint8_t const flags_end,
	containers::span<cv_bytes_t> out
) -> void {
	auto remaining = containers::size(inputs);
	auto input = containers::data(inputs);
	auto consume = [&](bounded::integer<1, 16> const count) {
		input += count;
		remaining -= count;
		out = containers::drop(out, count);
		if (increment_counter) {
			counter += std::uint64_t(count);
		}
	};
	template for (constexpr auto lanes : {16_bi, 8_bi, 4_bi, 1_bi}) {
		if constexpr (lanes <= simd_degree) {
			while (remaining >= lanes) {
				hash_lanes(
					containers::span(input, lanes),
					blocks,
					key,
					counter,
					increment_counter,
					flags,
					flags_start,
					flags_end,
					containers::span(containers::begin(out), lanes)
				);
				consume(lanes);
			}
		}
	}
}

} // namespace blake3
