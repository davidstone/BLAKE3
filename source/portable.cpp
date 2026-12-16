export module blake3.portable;

import blake3.constants;
import blake3.util;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

namespace blake3 {

inline void g(
	std::uint32_t * state,
	std::size_t a,
	std::size_t b,
	std::size_t c,
	std::size_t d,
	std::uint32_t x,
	std::uint32_t y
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

inline auto round_fn(
	std::uint32_t state[16],
	std::uint32_t const * msg,
	bounded::integer<0, 6> const round
) -> void {
	// Select the message schedule based on the round.
	auto const & schedule = message_schedule[round];

	// Mix the columns.
	g(state, 0, 4, 8, 12, msg[schedule[0_bi]], msg[schedule[1_bi]]);
	g(state, 1, 5, 9, 13, msg[schedule[2_bi]], msg[schedule[3_bi]]);
	g(state, 2, 6, 10, 14, msg[schedule[4_bi]], msg[schedule[5_bi]]);
	g(state, 3, 7, 11, 15, msg[schedule[6_bi]], msg[schedule[7_bi]]);

	// Mix the rows.
	g(state, 0, 5, 10, 15, msg[schedule[8_bi]], msg[schedule[9_bi]]);
	g(state, 1, 6, 11, 12, msg[schedule[10_bi]], msg[schedule[11_bi]]);
	g(state, 2, 7, 8, 13, msg[schedule[12_bi]], msg[schedule[13_bi]]);
	g(state, 3, 4, 9, 14, msg[schedule[14_bi]], msg[schedule[15_bi]]);
}

inline void compress_pre(
	std::uint32_t state[16],
	std::uint32_t const cv[8],
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) {
	std::uint32_t block_words[16];
	block_words[0] = load32(block + 4 * 0);
	block_words[1] = load32(block + 4 * 1);
	block_words[2] = load32(block + 4 * 2);
	block_words[3] = load32(block + 4 * 3);
	block_words[4] = load32(block + 4 * 4);
	block_words[5] = load32(block + 4 * 5);
	block_words[6] = load32(block + 4 * 6);
	block_words[7] = load32(block + 4 * 7);
	block_words[8] = load32(block + 4 * 8);
	block_words[9] = load32(block + 4 * 9);
	block_words[10] = load32(block + 4 * 10);
	block_words[11] = load32(block + 4 * 11);
	block_words[12] = load32(block + 4 * 12);
	block_words[13] = load32(block + 4 * 13);
	block_words[14] = load32(block + 4 * 14);
	block_words[15] = load32(block + 4 * 15);

	state[0] = cv[0];
	state[1] = cv[1];
	state[2] = cv[2];
	state[3] = cv[3];
	state[4] = cv[4];
	state[5] = cv[5];
	state[6] = cv[6];
	state[7] = cv[7];
	state[8] = iv[0];
	state[9] = iv[1];
	state[10] = iv[2];
	state[11] = iv[3];
	state[12] = counter_low(counter);
	state[13] = counter_high(counter);
	state[14] = static_cast<std::uint32_t>(block_len);
	state[15] = static_cast<std::uint32_t>(flags);

	round_fn(state, &block_words[0], 0_bi);
	round_fn(state, &block_words[0], 1_bi);
	round_fn(state, &block_words[0], 2_bi);
	round_fn(state, &block_words[0], 3_bi);
	round_fn(state, &block_words[0], 4_bi);
	round_fn(state, &block_words[0], 5_bi);
	round_fn(state, &block_words[0], 6_bi);
}

export auto compress_in_place_portable(
	std::uint32_t cv[8],
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags
) -> void {
	std::uint32_t state[16];
	compress_pre(state, cv, block, block_len, counter, flags);
	cv[0] = state[0] ^ state[8];
	cv[1] = state[1] ^ state[9];
	cv[2] = state[2] ^ state[10];
	cv[3] = state[3] ^ state[11];
	cv[4] = state[4] ^ state[12];
	cv[5] = state[5] ^ state[13];
	cv[6] = state[6] ^ state[14];
	cv[7] = state[7] ^ state[15];
}

export auto compress_xof_portable(
	std::uint32_t const cv[8],
	std::uint8_t const block[block_length],
	std::uint8_t block_len,
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t out[64]
) -> void {
	std::uint32_t state[16];
	compress_pre(state, cv, block, block_len, counter, flags);

	store32(&out[0 * 4], state[0] ^ state[8]);
	store32(&out[1 * 4], state[1] ^ state[9]);
	store32(&out[2 * 4], state[2] ^ state[10]);
	store32(&out[3 * 4], state[3] ^ state[11]);
	store32(&out[4 * 4], state[4] ^ state[12]);
	store32(&out[5 * 4], state[5] ^ state[13]);
	store32(&out[6 * 4], state[6] ^ state[14]);
	store32(&out[7 * 4], state[7] ^ state[15]);
	store32(&out[8 * 4], state[8] ^ cv[0]);
	store32(&out[9 * 4], state[9] ^ cv[1]);
	store32(&out[10 * 4], state[10] ^ cv[2]);
	store32(&out[11 * 4], state[11] ^ cv[3]);
	store32(&out[12 * 4], state[12] ^ cv[4]);
	store32(&out[13 * 4], state[13] ^ cv[5]);
	store32(&out[14 * 4], state[14] ^ cv[6]);
	store32(&out[15 * 4], state[15] ^ cv[7]);
}

inline void hash_one_portable(
	std::uint8_t const * input,
	std::size_t blocks,
	std::uint32_t const key[8],
	std::uint64_t counter,
	std::uint8_t flags,
	std::uint8_t flags_start,
	std::uint8_t flags_end,
	std::uint8_t out[output_length]
) {
	std::uint32_t cv[8];
	std::memcpy(cv, key, key_length);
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
	std::uint32_t const key[8],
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
