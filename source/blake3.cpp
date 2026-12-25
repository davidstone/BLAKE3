module;

#include <bounded/conditional.hpp>

export module blake3.blake3;

import blake3.constants;
import blake3.invoke_maybe_parallel;
import blake3.portable;
import blake3.simd_degree;
import blake3.util;

import bounded;
import containers;
import numeric_traits;
import std_module;

using namespace bounded::literal;

namespace blake3 {

// There are some places where we want a static size that's equal to the
// simd_degree, but also at least 2.
constexpr auto simd_degree_or_2 = bounded::max(simd_degree, 2_bi);

// Has room for the most chaining values that `compress_subtree_wide` can write,
// which can be more than it does write
using wide_cvs_t = containers::span<
	cv_bytes_t,
	std::remove_const_t<decltype(simd_degree_or_2)>
>;

constexpr auto max_depth = 64_bi - bounded::log(chunk_length, 2_bi);

export using digest = containers::array<std::byte, output_length>;
export using key_t = containers::array<std::byte, cv_length>;
export using seek_t = bounded::integer<
	0,
	bounded::builtin_max_value<std::uint64_t>
>;

// internal flags
enum blake3_flags {
	CHUNK_START = 1 << 0,
	CHUNK_END = 1 << 1,
	PARENT = 1 << 2,
	ROOT = 1 << 3,
	KEYED_HASH = 1 << 4,
	DERIVE_KEY_CONTEXT = 1 << 5,
	DERIVE_KEY_MATERIAL = 1 << 6,
};

struct output_t {
	explicit output_t(
		cv_t const & input_cv_,
		block_view const block_,
		std::uint8_t block_len_,
		std::uint64_t counter_,
		std::uint8_t flags_
	):
		input_cv(input_cv_),
		counter(counter_),
		block(to_array(block_)),
		block_len(block_len_),
		flags(flags_)
	{
	}

	// Chaining values within a given chunk (specifically the compress_in_place
	// interface) are represented as words. This avoids unnecessary bytes<->words
	// conversion overhead in the portable implementation. However, the hash_many
	// interface handles both user input and parent node blocks, so it accepts
	// bytes. For that reason, chaining values in the CV stack are represented as
	// bytes.
	auto chaining_value(this output_t const & self) -> cv_bytes_t {
		auto cv_words = self.input_cv;
		compress_in_place(cv_words, self.block, self.block_len, self.counter, self.flags);
		return store_cv_words(cv_words);
	}
	
	auto root_bytes(
		this output_t const & self,
		seek_t const seek,
		containers::span<std::byte> const out
	) -> void {
		auto out_ptr = reinterpret_cast<std::uint8_t *>(containers::data(out));
		auto out_len = containers::size(out);
		auto output_block_counter = seek / 64_bi;
		auto const offset_within_block = seek % 64_bi;
		if (offset_within_block != 0_bi) {
			auto const wide_buf = compress_xof(
				self.input_cv,
				self.block,
				self.block_len,
				std::size_t(output_block_counter),
				self.flags | ROOT
			);
			auto const available_bytes = 64_bi - offset_within_block;
			auto const bytes = bounded::min(out_len, available_bytes);
			containers::uninitialized_copy_no_overlap(
				containers::take(containers::drop(wide_buf, offset_within_block), bytes),
				out_ptr
			);
			out_ptr += bytes;
			out_len -= bytes;
			++output_block_counter;
		}
		auto const full_blocks = out_len / block_length;
		auto const block_bytes = full_blocks * block_length;
		for (auto const n : containers::integer_range(full_blocks)) {
			containers::uninitialized_copy_no_overlap(
				compress_xof(
					self.input_cv,
					self.block,
					self.block_len,
					std::size_t(output_block_counter + n),
					self.flags | ROOT
				),
				out_ptr + block_length * n
			);
		}
		out_len -= block_bytes;
		if (out_len != 0_bi) {
			auto const wide_buf = compress_xof(
				self.input_cv,
				self.block,
				self.block_len,
				std::size_t(output_block_counter + full_blocks),
				self.flags | ROOT
			);
			containers::uninitialized_copy_no_overlap(
				containers::take(wide_buf, out_len),
				out_ptr + block_bytes
			);
		}
	}

private:
	cv_t input_cv;
	std::uint64_t counter;
	block_t block;
	std::uint8_t block_len;
	std::uint8_t flags;
};

constexpr auto load32(
	containers::span<std::byte const, bounded::constant_t<4>> const source
) -> std::uint32_t {
	return
		(std::uint32_t(source[0_bi]) << 0) |
		(std::uint32_t(source[1_bi]) << 8) |
		(std::uint32_t(source[2_bi]) << 16) |
		(std::uint32_t(source[3_bi]) << 24);
}

auto load_key_words(
	key_t const & key
) -> cv_t {
	return containers::to_array(containers::indexed_generate_n(
		8_bi,
		[&](auto const index) {
			constexpr auto size = 4_bi;
			return load32(containers::span(&key[index * size], size));
		}
	));
}

inline output_t parent_output(
	block_view const block,
	cv_t const & key,
	std::uint8_t flags
) {
	return output_t(key, block, std::size_t(block_length), 0, flags | PARENT);
}

template<typename T>
using power_2_t = bounded::integer<
	1,
	bounded::normalize<std::bit_floor(std::size_t(numeric_traits::max_value<T>))>
>;
// Largest power of two less than or equal to x. As a special case, returns 1
// when x is 0.
template<typename T>
inline auto round_down_to_power_of_2(T const x) -> power_2_t<T> {
	return bounded::assume_in_range<power_2_t<T>>(std::bit_floor(x == 0_bi ? 1 : std::size_t(x)));
}

using wide_input_len_t = bounded::integer<1, bounded::normalize<containers::maximum_array_size<std::uint8_t>>>;

// Given some input larger than one chunk, return the number of bytes that
// should go in the left subtree. This is the largest power-of-2 number of
// chunks that leaves at least 1 byte for the right subtree.
inline auto left_subtree_len(wide_input_len_t const input_len) {
	// Subtract 1 to reserve at least one byte for the right side. input_len
	// should always be greater than chunk_length.
	auto const full_chunks = (input_len - 1_bi) / chunk_length;
	return round_down_to_power_of_2(full_chunks) * chunk_length;
}

struct chunk_state {
	explicit constexpr chunk_state(cv_t const key, std::uint64_t const counter_, std::uint8_t const flags_):
		cv(key),
		m_counter(counter_),
		m_flags(flags_)
	{
	}

	auto len(this chunk_state const & self) -> std::size_t {
		return std::size_t(block_length) * self.blocks_compressed + self.buf_len;
	}

	auto flags(this chunk_state const & self) -> std::uint8_t {
		return self.m_flags;
	}
	auto counter(this chunk_state const & self) -> std::size_t {
		return self.m_counter;
	}
	auto add_chunks(this chunk_state & self, std::size_t const value) -> void {
		self.m_counter += value;
	}

	auto fill_buf(
		this chunk_state & self,
		std::uint8_t const * input,
		std::size_t input_len
	) -> std::size_t {
		auto const take = bounded::min(std::size_t(block_length) - self.buf_len, input_len);
		auto const dest = containers::data(self.buf) + self.buf_len;
		std::memcpy(dest, input, take);
		self.buf_len += static_cast<std::uint8_t>(take);
		return take;
	}
	
	auto maybe_start_flag(this chunk_state const & self) -> std::uint8_t {
		if (self.blocks_compressed == 0) {
			return CHUNK_START;
		} else {
			return 0;
		}
	}

	auto update(
		this chunk_state & self,
		std::uint8_t const * input,
		std::size_t input_len
	) -> void {
		if (self.buf_len > 0) {
			std::size_t take = self.fill_buf(input, input_len);
			input += take;
			input_len -= take;
			if (input_len > 0) {
				compress_in_place(
					self.cv,
					self.buf,
					std::size_t(block_length),
					self.counter(),
					self.flags() | self.maybe_start_flag()
				);
				self.blocks_compressed += 1;
				self.buf_len = 0;
				containers::copy(
					containers::repeat_n(block_length, std::uint8_t(0)),
					containers::begin(self.buf)
				);
			}
		}
	
		while (input_len > block_length) {
			compress_in_place(
				self.cv,
				block_view(input, block_length),
				std::size_t(block_length),
				self.counter(),
				self.flags() | self.maybe_start_flag()
			);
			self.blocks_compressed += 1;
			input += block_length;
			input_len -= block_length;
		}
	
		self.fill_buf(input, input_len);
	}
	
	auto output(this chunk_state const & self) -> output_t {
		std::uint8_t block_flags = self.flags() | self.maybe_start_flag() | CHUNK_END;
		return output_t(self.cv, self.buf, self.buf_len, self.counter(), block_flags);
	}

private:	
	cv_t cv;
	std::uint64_t m_counter = 0;
	block_t buf = {};
	std::uint8_t buf_len = 0;
	std::uint8_t blocks_compressed = 0;
	std::uint8_t m_flags;
};

// Use SIMD parallelism to hash up to simd_degree chunks at the same time
// on a single thread. Write out the chunk chaining values and return the
// number of chunks hashed. These chunks are never the root and never empty;
// those cases use a different codepath.
inline std::size_t compress_chunks_parallel(
	std::uint8_t const * input,
	bounded::integer<1, bounded::normalize<simd_degree * chunk_length>> const input_len,
	cv_t const & key,
	std::uint64_t chunk_counter,
	std::uint8_t flags,
	wide_cvs_t const out
) {
	auto const chunks_array_len = input_len / chunk_length;
	auto const input_position = chunks_array_len * chunk_length;
	auto const chunks_array = containers::make_static_vector(containers::indexed_generate_n(
		chunks_array_len,
		[&](auto const index) { return input + index * chunk_length; }
	));

	hash_many(
		chunks_array,
		chunk_length / block_length,
		key,
		chunk_counter,
		true,
		flags,
		CHUNK_START,
		CHUNK_END,
		out
	);

	// Hash the remaining partial chunk, if there is one. Note that the empty
	// chunk (meaning the empty message) is a different codepath.
	if (input_len > input_position) {
		std::uint64_t counter = chunk_counter + static_cast<std::uint64_t>(chunks_array_len);
		auto chunk = chunk_state(key, counter, flags);
		chunk.update(&input[std::size_t(input_position)], std::size_t(input_len - input_position));
		out[chunks_array_len] = chunk.output().chaining_value();
		return std::size_t(chunks_array_len) + 1;
	} else {
		return std::size_t(chunks_array_len);
	}
}

// Use SIMD parallelism to hash up to simd_degree parents at the same time
// on a single thread. Write out the parent chaining values and return the
// number of parents hashed. (If there's an odd input chaining value left over,
// return it as an additional output.) These parents are never the root and
// never empty; those cases use a different codepath.
template<containers::array_size_type<cv_bytes_t> capacity>
inline std::size_t compress_parents_parallel(
	containers::array<cv_bytes_t, capacity> const & child_chaining_values,
	bounded::integer<2, bounded::normalize<capacity>> const num_chaining_values,
	cv_t const & key,
	std::uint8_t flags,
	containers::span<cv_bytes_t> const out
) {
	auto const parents_array_len = num_chaining_values / 2_bi;
	// Each parent block is two adjacent chaining values. A pointer to the bytes
	// of one chaining value can't be used to reach the next one, so get the
	// pointers from the entire array.
	auto const child_bytes = reinterpret_cast<std::uint8_t const *>(
		std::addressof(child_chaining_values)
	);
	auto const parents_array = containers::make_static_vector(containers::indexed_generate_n(
		parents_array_len,
		[&](auto const index) { return child_bytes + index * block_length; }
	));

	hash_many(
		parents_array,
		1_bi,
		key,
		0, // Parents always use counter 0.
		false,
		flags | PARENT,
		0, // Parents have no start flags.
		0, // Parents have no end flags.
		out
	);

	// If there's an odd child left over, it becomes an output.
	if (num_chaining_values > 2_bi * parents_array_len) {
		out[parents_array_len] = child_chaining_values[2_bi * parents_array_len];
		return std::size_t(parents_array_len) + 1;
	} else {
		return std::size_t(parents_array_len);
	}
}

// The wide helper function returns (writes out) an array of chaining values
// and returns the length of that array. The number of chaining values returned
// is the dynamically detected SIMD degree, at most simd_degree. Or fewer,
// if the input is shorter than that many chunks. The reason for maintaining a
// wide array of chaining values going back up the tree, is to allow the
// implementation to hash as many parents in parallel as possible.
//
// As a special case when the SIMD degree is 1, this function will still return
// at least 2 outputs. This guarantees that this function doesn't perform the
// root compression. (If it did, it would use the wrong flags, and also we
// wouldn't be able to implement extendable output.) Note that this function is
// not used when the whole input is only 1 chunk long; that's a different
// codepath.
//
// Why not just have the caller split the input on the first update(), instead
// of implementing this special rule? Because we don't want to limit SIMD or
// multi-threading parallelism for that update().
std::size_t compress_subtree_wide(
	std::uint8_t const * input,
	wide_input_len_t const input_len,
	cv_t const & key,
	std::uint64_t chunk_counter,
	std::uint8_t flags,
	wide_cvs_t const out,
	bool use_tbb
) {
	// Note that the single chunk case does *not* bump the SIMD degree up to 2
	// when it is 1. If this implementation adds multi-threading in the future,
	// this gives us the option of multi-threading even the 2-chunk case, which
	// can help performance on smaller platforms.
	if (input_len <= simd_degree * chunk_length) {
		return compress_chunks_parallel(
			input,
			bounded::decrease_max<bounded::normalize<simd_degree * chunk_length>>(input_len),
			key,
			chunk_counter,
			flags,
			out
		);
	}

	// With more than simd_degree chunks, we need to recurse. Start by dividing
	// the input into left and right subtrees. (Note that this is only optimal
	// as long as the SIMD degree is a power of 2. If we ever get a SIMD degree
	// of 3 or something, we'll need a more complicated strategy.)
	auto const left_input_len = left_subtree_len(input_len);
	auto const right_input_len = bounded::increase_min<1>(input_len - left_input_len);
	std::uint8_t const * right_input = &input[std::size_t(left_input_len)];
	std::uint64_t right_chunk_counter =
		chunk_counter + static_cast<std::uint64_t>(left_input_len / chunk_length);

	// Make space for the child outputs. Here we use simd_degree_or_2 to
	// account for the special case of returning 2 outputs when the SIMD degree
	// is 1.
	containers::array<cv_bytes_t, 2_bi * simd_degree_or_2> cv_array;
	auto const left_cvs = wide_cvs_t(containers::take(cv_array, simd_degree_or_2));
	auto const right_cvs = wide_cvs_t(containers::drop(cv_array, simd_degree_or_2));

	// Recurse!
	auto left_n = 0UZ;
	auto right_n = 0UZ;

	auto left = [&] noexcept {
		left_n = compress_subtree_wide(
			input,
			left_input_len,
			key,
			chunk_counter,
			flags,
			left_cvs,
			use_tbb
		);
	};
	auto right = [&] noexcept {
		right_n = compress_subtree_wide(
			right_input,
			right_input_len,
			key,
			right_chunk_counter,
			flags,
			right_cvs,
			use_tbb
		);
	};
	invoke_maybe_parallel(left, right, use_tbb);

	// The special case again. If simd_degree=1, then we'll have left_n=1 and
	// right_n=1. Rather than compressing them into a single output, return
	// them directly, to make sure we always have at least two outputs.
	if (left_n == 1) {
		containers::uninitialized_copy_no_overlap(
			containers::take(cv_array, 2_bi),
			containers::begin(out)
		);
		return 2;
	}

	// Otherwise, do one layer of parent node compression.
	auto const num_chaining_values = bounded::assume_in_range(
		left_n + right_n,
		2_bi,
		simd_degree_or_2 * 2_bi
	);
	return compress_parents_parallel(
		cv_array,
		num_chaining_values,
		key,
		flags,
		out
	);
}

// Hash a subtree with compress_subtree_wide(), and then condense the resulting
// list of chaining values down to a single parent node. Don't compress that
// last parent node, however. Instead, return its message bytes (the
// concatenated chaining values of its children). This is necessary when the
// first call to update() supplies a complete subtree, because the topmost
// parent node of that subtree could end up being the root. It's also necessary
// for extended output in the general case.
//
// As with compress_subtree_wide(), this function is not used on inputs of 1
// chunk or less. That's a different codepath.
inline auto compress_subtree_to_parent_node(
	std::uint8_t const * input,
	bounded::integer<
		bounded::normalize<chunk_length + 1_bi>,
		bounded::normalize<containers::maximum_array_size<std::uint8_t>>
	> const input_len,
	cv_t const & key,
	std::uint64_t chunk_counter,
	std::uint8_t flags,
	bool use_tbb
) -> containers::array<cv_bytes_t, 2_bi> {
	containers::array<cv_bytes_t, simd_degree_or_2> cv_array;
	using num_cvs_t = bounded::integer<0, bounded::normalize<simd_degree_or_2>>;
	auto num_cvs = bounded::assume_in_range<num_cvs_t>(
		compress_subtree_wide(
			input,
			input_len,
			key,
			chunk_counter,
			flags,
			cv_array,
			use_tbb
		)
	);
	// The following loop never executes when simd_degree_or_2 is 2, because
	// as we just asserted, num_cvs will always be <=2 in that case. But GCC
	// (particularly GCC 8.5) can't tell that it never executes, and if NDEBUG is
	// set then it emits incorrect warnings here. We tried a few different
	// hacks to silence these, but in the end our hacks just produced different
	// warnings (see https://github.com/BLAKE3-team/BLAKE3/pull/380). Out of
	// desperation, we ifdef out this entire loop when we know it's not needed.
	if constexpr (simd_degree_or_2 > 2_bi) {
		// If simd_degree_or_2 is greater than 2 and there's enough input,
		// compress_subtree_wide() returns more than 2 chaining values. Condense
		// them into 2 by forming parent nodes repeatedly.
		containers::array<cv_bytes_t, simd_degree_or_2 / 2_bi> out_array;
		while (num_cvs > 2) {
			num_cvs = bounded::assume_in_range<num_cvs_t>(
				compress_parents_parallel(
					cv_array,
					bounded::increase_min<2>(num_cvs),
					key,
					flags,
					out_array
				)
			);
			containers::uninitialized_copy_no_overlap(
				containers::take(out_array, num_cvs),
				containers::begin(cv_array)
			);
		}
	}
	return containers::to_array(containers::take(cv_array, 2_bi));
}

export struct hasher {
	constexpr hasher():
		hasher(iv, 0)
	{
	}
	static constexpr auto make_keyed(
		key_t const & key
	) -> hasher {
		return hasher(load_key_words(key), KEYED_HASH);
	}
	static constexpr auto make_derived_keyed(
		containers::string_view const context
	) -> hasher {
		auto context_hasher = hasher(iv, DERIVE_KEY_CONTEXT);
		context_hasher.update(containers::as_bytes(context));
		auto const context_key = context_hasher.finalize();
		return hasher(load_key_words(context_key), DERIVE_KEY_MATERIAL);
	}

	auto update(
		this hasher & self,
		containers::span<std::byte const> const input
	) -> void {
		constexpr auto use_tbb = false;
		self.update_base(input, use_tbb);
	}
	
#if defined(BLAKE3_USE_TBB)
	auto update_tbb(
		this hasher & self,
		containers::span<std::byte const> const input
	) -> void {
		constexpr auto use_tbb = true;
		self.update_base(input, use_tbb);
	}
#endif // BLAKE3_USE_TBB
	
	auto finalize_seek(
		this hasher const & self,
		seek_t const seek,
		containers::span<std::byte> const out
	) -> void {
		// Explicitly checking for zero avoids causing UB by passing a null pointer
		// to std::memcpy. This comes up in practice with things like:
		//   auto v = containers::vector<std::byte>();
		//   hasher.finalize(v);
		if (containers::is_empty(out)) {
			return;
		}
	
		// If the subtree stack is empty, then the current chunk is the root.
		if (self.cv_stack_len == 0) {
			output_t output = self.chunk.output();
			output.root_bytes(seek, out);
			return;
		}
		// If there are any bytes in the chunk state, finalize that chunk and do a
		// roll-up merge between that chunk hash and every subtree in the stack. In
		// this case, the extra merge loop at the end of update
		// guarantees that none of the subtrees in the stack need to be merged with
		// each other first. Otherwise, if there are no bytes in the chunk state,
		// then the top of the stack is a chunk hash, and we start the merge from
		// that.
		auto const has_chunk_states = self.chunk.len() > 0;
		// There are always at least 2 CVs in the stack in the empty case.
		std::size_t cvs_remaining = has_chunk_states ? self.cv_stack_len : self.cv_stack_len - 2;
		auto output = has_chunk_states ?
			self.chunk.output() :
			parent_output(
				block_view(containers::data(self.cv_stack) + cvs_remaining * cv_length, block_length),
				self.key,
				self.chunk.flags()
			);
		while (cvs_remaining > 0) {
			cvs_remaining -= 1;
			auto const parent_block = containers::to_array(containers::concatenate_view(
				containers::span(containers::data(self.cv_stack) + cvs_remaining * cv_length, cv_length),
				output.chaining_value()
			));
			output = parent_output(parent_block, self.key, self.chunk.flags());
		}
		output.root_bytes(seek, out);
	}
	
	auto finalize(this hasher const & self, containers::span<std::byte> const out) -> void {
		self.finalize_seek(0_bi, out);
	}
	
	auto finalize(this hasher const & self) -> digest {
		digest out;
		self.finalize_seek(0_bi, out);
		return out;
	}
	
	auto reset(this hasher & self) -> void {
		self.chunk = chunk_state(self.key, 0, self.chunk.flags());
		self.cv_stack_len = 0;
	}
	
private:
	explicit constexpr hasher(cv_t const key_, std::uint8_t flags):
		key(key_),
		chunk(key_, 0, flags)
	{
	}

	// As described in `push_cv` below, we do "lazy merging", delaying
	// merges until right before the next CV is about to be added. This is
	// different from the reference implementation. Another difference is that we
	// aren't always merging 1 chunk at a time. Instead, each CV might represent
	// any power-of-two number of chunks, as long as the smaller-above-larger stack
	// order is maintained. Instead of the "count the trailing 0-bits" algorithm
	// described in the spec, we use a "count the total number of 1-bits" variant
	// that doesn't require us to retain the subtree size of the CV on top of the
	// stack. The principle is the same: each CV that should remain in the stack is
	// represented by a 1-bit in the total number of chunks (or bytes) so far.
	auto merge_cv_stack(this hasher & self, std::uint64_t total_len) -> void {
		std::size_t post_merge_stack_len = static_cast<std::size_t>(std::popcount(total_len));
		while (self.cv_stack_len > post_merge_stack_len) {
			auto const parent_node = containers::data(self.cv_stack) + (self.cv_stack_len - 2) * std::size_t(output_length);
			output_t output = parent_output(
				block_view(parent_node, block_length),
				self.key,
				self.chunk.flags()
			);
			containers::uninitialized_copy_no_overlap(output.chaining_value(), parent_node);
			self.cv_stack_len -= 1;
		}
	}

	// In reference_impl.rs, we merge the new CV with existing CVs from the stack
	// before pushing it. We can do that because we know more input is coming, so
	// we know none of the merges are root.
	//
	// This setting is different. We want to feed as much input as possible to
	// compress_subtree_wide(), without setting aside anything for the chunk_state.
	// If the user gives us 64 KiB, we want to parallelize over all 64 KiB at once
	// as a single subtree, if at all possible.
	//
	// This leads to two problems:
	// 1) This 64 KiB input might be the only call that ever gets made to update.
	//    In this case, the root node of the 64 KiB subtree would be the root node
	//    of the whole tree, and it would need to be ROOT finalized. We can't
	//    compress it until we know.
	// 2) This 64 KiB input might complete a larger tree, whose root node is
	//    similarly going to be the root of the whole tree. For example, maybe
	//    we have 196 KiB (that is, 128 + 64) hashed so far. We can't compress the
	//    node at the root of the 256 KiB subtree until we know how to finalize it.
	//
	// The second problem is solved with "lazy merging". That is, when we're about
	// to add a CV to the stack, we don't merge it with anything first, as the
	// reference impl does. Instead we do merges using the *previous* CV that was
	// added, which is sitting on top of the stack, and we put the new CV
	// (unmerged) on top of the stack afterwards. This guarantees that we never
	// merge the root node until finalize().
	//
	// Solving the first problem requires an additional tool,
	// compress_subtree_to_parent_node. That function always returns the top
	// *two* chaining values of the subtree it's compressing. We then do lazy
	// merging with each of them separately, so that the second CV will always
	// remain unmerged. (That also helps us support extendable output when we're
	// hashing an input all-at-once.)
	auto push_cv(
		this hasher & self,
		containers::span<std::uint8_t const, cv_length_t> const new_cv,
		std::uint64_t chunk_counter
	) -> void {
		self.merge_cv_stack(chunk_counter);
		containers::uninitialized_copy_no_overlap(
			new_cv,
			containers::data(self.cv_stack) + self.cv_stack_len * std::size_t(cv_length)
		);
		++self.cv_stack_len;
	}
	
	auto update_base(
		this hasher & self,
		containers::span<std::byte const> const input,
		bool use_tbb
	) -> void {
		// Explicitly checking for zero avoids causing UB by passing a null pointer
		// to std::memcpy. This comes up in practice with things like:
		//   std::vector<std::uint8_t> v;
		//   hasher.update(v.data(), v.size());
		if (containers::is_empty(input)) {
			return;
		}
	
		auto input_bytes = reinterpret_cast<std::uint8_t const *>(containers::data(input));
		auto input_len = std::size_t(containers::size(input));
	
		// If we have some partial chunk bytes in the internal chunk_state, we need
		// to finish that chunk first.
		if (self.chunk.len() > 0) {
			std::size_t take = std::size_t(chunk_length) - self.chunk.len();
			if (take > input_len) {
				take = input_len;
			}
			self.chunk.update(input_bytes, take);
			input_bytes += take;
			input_len -= take;
			// If we've filled the current chunk and there's more coming, finalize this
			// chunk and proceed. In this case we know it's not the root.
			if (input_len > 0) {
				output_t output = self.chunk.output();
				auto const chunk_cv = output.chaining_value();
				self.push_cv(chunk_cv, self.chunk.counter());
				self.chunk = chunk_state(self.key, self.chunk.counter() + 1, self.chunk.flags());
			} else {
				return;
			}
		}
	
		// Now the chunk_state is clear, and we have more input. If there's more than
		// a single chunk (so, definitely not the root chunk), hash the largest whole
		// subtree we can, with the full benefits of SIMD (and maybe in the future,
		// multi-threading) parallelism. Two restrictions:
		// - The subtree has to be a power-of-2 number of chunks. Only subtrees along
		//   the right edge can be incomplete, and we don't know where the right edge
		//   is going to be until we get to finalize().
		// - The subtree must evenly divide the total number of chunks up until this
		//   point (if total is not 0). If the current incomplete subtree is only
		//   waiting for 1 more chunk, we can't hash a subtree of 4 chunks. We have
		//   to complete the current subtree first.
		// Because we might need to break up the input to form powers of 2, or to
		// evenly divide what we already have, this part runs in a loop.
		while (input_len > chunk_length) {
			std::uint64_t count_so_far = self.chunk.counter() * std::uint64_t(chunk_length);
			// Shrink the subtree_len so it evenly divides the count so far. We know
			// that subtree_len itself is a power of 2, so we can use a bitmasking
			// trick instead of an actual remainder operation.
			//
			// An aside: We don't have to shrink subtree_len quite this much. For
			// example, if count_so_far is 1, we could pass 2 chunks to
			// compress_subtree_to_parent_node. Since we'll get 2 CVs back, we'll still
			// get the right answer in the end, and we might get to use 2-way SIMD
			// parallelism. The problem with this optimization, is that it gets us
			// stuck always hashing 2 chunks. The total number of chunks will remain
			// odd, and we'll never graduate to higher degrees of parallelism. See
			// https://github.com/BLAKE3-team/BLAKE3/issues/69.
			auto const subtree_len = 1UZ << bounded::min(
				std::bit_width(input_len | 1) - 1,
				std::countr_zero(count_so_far)
			);
			// The shrunken subtree_len might now be 1 chunk long. If so, hash that one
			// chunk by itself. Otherwise, compress the subtree into a pair of CVs.
			std::uint64_t subtree_chunks = subtree_len / std::uint64_t(chunk_length);
			if (subtree_len <= chunk_length) {
				auto chunk = chunk_state(self.key, self.chunk.counter(), self.chunk.flags());
				chunk.update(input_bytes, subtree_len);
				output_t output = chunk.output();
				auto const cv = output.chaining_value();
				self.push_cv(cv, chunk.counter());
			} else {
				// This is the high-performance happy path, though getting here depends
				// on the caller giving us a long enough input.
				auto const cv_pair = compress_subtree_to_parent_node(
					input_bytes,
					bounded::assume_in_range(
						subtree_len,
						chunk_length + 1_bi,
						bounded::constant<containers::maximum_array_size<std::uint8_t>>
					),
					self.key,
					self.chunk.counter(),
					self.chunk.flags(),
					use_tbb
				);
				self.push_cv(cv_pair[0_bi], self.chunk.counter());
				self.push_cv(
					cv_pair[1_bi],
					self.chunk.counter() + (subtree_chunks / 2)
				);
			}
			self.chunk.add_chunks(subtree_chunks);
			input_bytes += subtree_len;
			input_len -= subtree_len;
		}
	
		// If there's any remaining input less than a full chunk, add it to the chunk
		// state. In that case, also do a final merge loop to make sure the subtree
		// stack doesn't contain any unmerged pairs. The remaining input means we
		// know these merges are non-root. This merge loop isn't strictly necessary
		// here, because push_chunk_cv already does its own merge loop, but it
		// simplifies finalize below.
		if (input_len > 0) {
			self.chunk.update(input_bytes, input_len);
			self.merge_cv_stack(self.chunk.counter());
		}
	}
	
	cv_t key;
	chunk_state chunk;
	std::uint8_t cv_stack_len = 0;
	// The stack size is max_depth + 1 because we do lazy merging. For example,
	// with 7 chunks, we have 3 entries in the stack. Adding an 8th chunk
	// requires a 4th entry, rather than merging everything down to 1, because we
	// don't know whether more input is coming. This is different from how the
	// reference implementation does things.
	containers::array<std::uint8_t, (max_depth + 1_bi) * output_length> cv_stack;
};

} // namespace blake3
