export module blake3.portable;

import blake3.constants;
import blake3.util;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

namespace blake3 {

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
	state[a] = state[a] + state[b] + x;
	state[d] = std::rotr(state[d] ^ state[a], 16);
	state[c] = state[c] + state[d];
	state[b] = std::rotr(state[b] ^ state[c], 12);
	state[a] = state[a] + state[b] + y;
	state[d] = std::rotr(state[d] ^ state[a], 8);
	state[c] = state[c] + state[d];
	state[b] = std::rotr(state[b] ^ state[c], 7);
}

using block_words_t = containers::array<std::uint32_t, 16_bi>;

inline auto round_fn(
	state_t & state,
	block_words_t const & msg,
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
	auto const block_words = block_words_t{
		load32(block + 4 * 0),
		load32(block + 4 * 1),
		load32(block + 4 * 2),
		load32(block + 4 * 3),
		load32(block + 4 * 4),
		load32(block + 4 * 5),
		load32(block + 4 * 6),
		load32(block + 4 * 7),
		load32(block + 4 * 8),
		load32(block + 4 * 9),
		load32(block + 4 * 10),
		load32(block + 4 * 11),
		load32(block + 4 * 12),
		load32(block + 4 * 13),
		load32(block + 4 * 14),
		load32(block + 4 * 15),
	};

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

export auto compress_in_place_portable(
	cv_t & cv,
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> void {
	auto const state = compress_pre(cv, block, block_len, counter, flags);
	cv[0_bi] = state[0_bi] ^ state[8_bi];
	cv[1_bi] = state[1_bi] ^ state[9_bi];
	cv[2_bi] = state[2_bi] ^ state[10_bi];
	cv[3_bi] = state[3_bi] ^ state[11_bi];
	cv[4_bi] = state[4_bi] ^ state[12_bi];
	cv[5_bi] = state[5_bi] ^ state[13_bi];
	cv[6_bi] = state[6_bi] ^ state[14_bi];
	cv[7_bi] = state[7_bi] ^ state[15_bi];
}

export auto compress_xof_portable(
	cv_t const & cv,
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
) -> void {
	auto const state = compress_pre(cv, block, block_len, counter, flags);

	store32(&out[0 * 4], state[0_bi] ^ state[8_bi]);
	store32(&out[1 * 4], state[1_bi] ^ state[9_bi]);
	store32(&out[2 * 4], state[2_bi] ^ state[10_bi]);
	store32(&out[3 * 4], state[3_bi] ^ state[11_bi]);
	store32(&out[4 * 4], state[4_bi] ^ state[12_bi]);
	store32(&out[5 * 4], state[5_bi] ^ state[13_bi]);
	store32(&out[6 * 4], state[6_bi] ^ state[14_bi]);
	store32(&out[7 * 4], state[7_bi] ^ state[15_bi]);
	store32(&out[8 * 4], state[8_bi] ^ cv[0_bi]);
	store32(&out[9 * 4], state[9_bi] ^ cv[1_bi]);
	store32(&out[10 * 4], state[10_bi] ^ cv[2_bi]);
	store32(&out[11 * 4], state[11_bi] ^ cv[3_bi]);
	store32(&out[12 * 4], state[12_bi] ^ cv[4_bi]);
	store32(&out[13 * 4], state[13_bi] ^ cv[5_bi]);
	store32(&out[14 * 4], state[14_bi] ^ cv[6_bi]);
	store32(&out[15 * 4], state[15_bi] ^ cv[7_bi]);
}

inline void hash_one_portable(
	std::uint8_t const * input,
	std::size_t blocks,
	cv_t const & key,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t out[output_length]
) {
	auto cv = key;
	std::uint8_t block_flags = flags | flags_start;
	while (blocks > 0) {
		if (blocks == 1) {
			block_flags |= flags_end;
		}
		compress_in_place_portable(cv, input, block_length, counter, block_flags);
		input = &input[block_length];
		blocks -= 1;
		block_flags = flags;
	}
	store_cv_words(out, cv);
}

export auto hash_many_portable(
	std::uint8_t const * const * inputs,
	std::size_t num_inputs,
	std::size_t blocks,
	cv_t const & key,
	std::uint64_t counter,
	bool increment_counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t * out
) -> void {
	while (num_inputs > 0) {
		hash_one_portable(inputs[0], blocks, key, counter, flags, flags_start, flags_end, out);
		if (increment_counter) {
			counter += 1;
		}
		inputs += 1;
		num_inputs -= 1;
		out = &out[output_length];
	}
}

} // namespace blake3
