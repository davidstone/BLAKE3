export module blake3.portable;

import blake3.constants;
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

using state_t = containers::array<std::uint32_t, 16_bi>;

inline void g(
	state_t & state,
	containers::index_type<state_t> const a,
	containers::index_type<state_t> const b,
	containers::index_type<state_t> const c,
	containers::index_type<state_t> const d,
	std::uint32_t const x,
	std::uint32_t const y
) {
	auto impl = [&](std::uint32_t const a_offset, int const d_shift, int const b_shift) {
		state[a] = state[a] + state[b] + a_offset;
		state[d] = std::rotr(state[d] ^ state[a], d_shift);
		state[c] = state[c] + state[d];
		state[b] = std::rotr(state[b] ^ state[c], b_shift);
	};
	impl(x, 16, 12);
	impl(y, 8, 7);
}

inline auto round_fn(
	state_t & state,
	containers::array<std::uint32_t, 16_bi> const & msg,
	bounded::integer<0, 6> const round
) -> void {
	// Select the message schedule based on the round.
	auto const & schedule = message_schedule[round];

	// Mix the columns.
	g(state, 0_bi, 4_bi, 8_bi, 12_bi, msg[schedule[0_bi]], msg[schedule[1_bi]]);
	g(state, 1_bi, 5_bi, 9_bi, 13_bi, msg[schedule[2_bi]], msg[schedule[3_bi]]);
	g(state, 2_bi, 6_bi, 10_bi, 14_bi, msg[schedule[4_bi]], msg[schedule[5_bi]]);
	g(state, 3_bi, 7_bi, 11_bi, 15_bi, msg[schedule[6_bi]], msg[schedule[7_bi]]);

	// Mix the rows.
	g(state, 0_bi, 5_bi, 10_bi, 15_bi, msg[schedule[8_bi]], msg[schedule[9_bi]]);
	g(state, 1_bi, 6_bi, 11_bi, 12_bi, msg[schedule[10_bi]], msg[schedule[11_bi]]);
	g(state, 2_bi, 7_bi, 8_bi, 13_bi, msg[schedule[12_bi]], msg[schedule[13_bi]]);
	g(state, 3_bi, 4_bi, 9_bi, 14_bi, msg[schedule[14_bi]], msg[schedule[15_bi]]);
}

inline auto compress_pre(
	cv_t const & cv,
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> state_t {
	auto const block_words = containers::to_array(containers::indexed_generate_n(
		16_bi,
		[&](bounded::integer<0, 15> const index) { return load32(block + 4_bi * index); }
	));

	auto state = state_t{
		cv[0_bi],
		cv[1_bi],
		cv[2_bi],
		cv[3_bi],
		cv[4_bi],
		cv[5_bi],
		cv[6_bi],
		cv[7_bi],
		iv[0_bi],
		iv[1_bi],
		iv[2_bi],
		iv[3_bi],
		counter_low(counter),
		counter_high(counter),
		static_cast<std::uint32_t>(block_len),
		static_cast<std::uint32_t>(flags),
	};

	round_fn(state, block_words, 0_bi);
	round_fn(state, block_words, 1_bi);
	round_fn(state, block_words, 2_bi);
	round_fn(state, block_words, 3_bi);
	round_fn(state, block_words, 4_bi);
	round_fn(state, block_words, 5_bi);
	round_fn(state, block_words, 6_bi);
	return state;
}

export auto compress_in_place(
	cv_t & cv,
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> void {
	auto const state = compress_pre(cv, block, block_len, counter, flags);
	for (auto const n : containers::integer_range(8_bi)) {
		cv[n] = state[n] ^ state[n + 8_bi];
	}
}

export auto compress_xof(
	cv_t const & cv,
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
) -> void {
	auto const state = compress_pre(cv, block, block_len, counter, flags);
	for (auto const n : containers::integer_range(8_bi)) {
		store32(out + n * 4_bi, state[n] ^ state[n + 8_bi]);
	}
	for (auto const n : containers::integer_range(8_bi, 16_bi)) {
		store32(out + n * 4_bi, state[n] ^ cv[n - 8_bi]);
	}
}

inline void hash_one(
	std::uint8_t const * input,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t out[output_length]
) {
	auto cv = key;
	std::uint8_t block_flags = flags | flags_start;
	for (auto const block : containers::integer_range(blocks)) {
		if (block + 1_bi == blocks) {
			block_flags |= flags_end;
		}
		compress_in_place(cv, input, block_length, counter, block_flags);
		input += block_length;
		block_flags = flags;
	}
	store_cv_words(out, cv);
}

export auto hash_many(
	containers::span<std::uint8_t const * const> const inputs,
	bounded::integer<1, 16> const blocks,
	cv_t const & key,
	std::uint64_t const counter,
	bool const increment_counter,
	std::uint8_t const flags,
	std::uint8_t const flags_start,
	std::uint8_t const flags_end,
	std::uint8_t * const out
) -> void {
	for (auto const n : containers::integer_range(containers::size(inputs))) {
		hash_one(
			inputs[n],
			blocks,
			key,
			counter + std::size_t(increment_counter ? n : 0_bi),
			flags,
			flags_start,
			flags_end,
			out + n * bounded::constant<output_length>
		);
	}
}

export auto xof_many(
	cv_t const & cv,
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64],
	std::size_t outblocks
) -> void {
	for (std::size_t i = 0; i < outblocks; ++i) {
		compress_xof(cv, block, block_len, counter + i, flags, out + 64 * i);
	}
}

} // namespace blake3
