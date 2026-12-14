module;

#include <blake3/platform.h>
#include <cassert>

export module blake3.blake3;

import blake3.constants;
import blake3.dispatch;
import blake3.simd_degree;
import blake3.util;

import bounded;
import containers;
import std_module;

namespace blake3 {

#if defined(BLAKE3_IS_X86)
#define MAX_SIMD_DEGREE 16
#elif defined __ARM_NEON
#define MAX_SIMD_DEGREE 4
#else
#define MAX_SIMD_DEGREE 1
#endif

// There are some places where we want a static size that's equal to the
// MAX_SIMD_DEGREE, but also at least 2.
#define MAX_SIMD_DEGREE_OR_2 (MAX_SIMD_DEGREE > 2 ? MAX_SIMD_DEGREE : 2)

constexpr auto chunk_length = 1024;
constexpr auto max_depth = 54;

// internal flags
enum blake3_flags {
  CHUNK_START         = 1 << 0,
  CHUNK_END           = 1 << 1,
  PARENT              = 1 << 2,
  ROOT                = 1 << 3,
  KEYED_HASH          = 1 << 4,
  DERIVE_KEY_CONTEXT  = 1 << 5,
  DERIVE_KEY_MATERIAL = 1 << 6,
};

struct chunk_state {
  std::uint32_t cv[8];
  std::uint64_t chunk_counter;
  std::uint8_t buf[block_length];
  std::uint8_t buf_len;
  std::uint8_t blocks_compressed;
  std::uint8_t flags;
};

export struct hasher {
  std::uint32_t key[8];
  chunk_state chunk;
  std::uint8_t cv_stack_len;
  // The stack size is MAX_DEPTH + 1 because we do lazy merging. For example,
  // with 7 chunks, we have 3 entries in the stack. Adding an 8th chunk
  // requires a 4th entry, rather than merging everything down to 1, because we
  // don't know whether more input is coming. This is different from how the
  // reference implementation does things.
  std::uint8_t cv_stack[(max_depth + 1) * output_length];
};

inline void chunk_state_init(chunk_state *self, const std::uint32_t key[8],
                             std::uint8_t flags) {
  std::memcpy(self->cv, key, key_length);
  self->chunk_counter = 0;
  containers::copy(
    containers::repeat_n(bounded::constant<block_length>, std::uint8_t(0)),
    self->buf
  );
  self->buf_len = 0;
  self->blocks_compressed = 0;
  self->flags = flags;
}

inline void chunk_state_reset(chunk_state *self, const std::uint32_t key[8],
                              std::uint64_t chunk_counter) {
  std::memcpy(self->cv, key, key_length);
  self->chunk_counter = chunk_counter;
  self->blocks_compressed = 0;
  containers::copy(
    containers::repeat_n(bounded::constant<block_length>, std::uint8_t(0)),
    self->buf
  );
  self->buf_len = 0;
}

inline std::size_t chunk_state_len(const chunk_state *self) {
  return (block_length * static_cast<std::size_t>(self->blocks_compressed)) +
         (static_cast<std::size_t>(self->buf_len));
}

inline std::size_t chunk_state_fill_buf(chunk_state *self,
                                   const std::uint8_t *input, std::size_t input_len) {
  std::size_t take = block_length - (static_cast<std::size_t>(self->buf_len));
  if (take > input_len) {
    take = input_len;
  }
  std::uint8_t *dest = self->buf + (static_cast<std::size_t>(self->buf_len));
  std::memcpy(dest, input, take);
  self->buf_len += static_cast<std::uint8_t>(take);
  return take;
}

inline std::uint8_t chunk_state_maybe_start_flag(const chunk_state *self) {
  if (self->blocks_compressed == 0) {
    return CHUNK_START;
  } else {
    return 0;
  }
}

typedef struct {
  std::uint32_t input_cv[8];
  std::uint64_t counter;
  std::uint8_t block[block_length];
  std::uint8_t block_len;
  std::uint8_t flags;
} output_t;

inline output_t make_output(const std::uint32_t input_cv[8],
                            const std::uint8_t block[block_length],
                            std::uint8_t block_len, std::uint64_t counter,
                            std::uint8_t flags) {
  output_t ret;
  std::memcpy(ret.input_cv, input_cv, 32);
  std::memcpy(ret.block, block, block_length);
  ret.block_len = block_len;
  ret.counter = counter;
  ret.flags = flags;
  return ret;
}

// Chaining values within a given chunk (specifically the compress_in_place
// interface) are represented as words. This avoids unnecessary bytes<->words
// conversion overhead in the portable implementation. However, the hash_many
// interface handles both user input and parent node blocks, so it accepts
// bytes. For that reason, chaining values in the CV stack are represented as
// bytes.
inline void output_chaining_value(const output_t *self, std::uint8_t cv[32]) {
  std::uint32_t cv_words[8];
  std::memcpy(cv_words, self->input_cv, 32);
  compress_in_place(cv_words, self->block, self->block_len,
                           self->counter, self->flags);
  store_cv_words(cv, cv_words);
}

inline void output_root_bytes(const output_t *self, std::uint64_t seek, std::uint8_t *out,
                              std::size_t out_len) {
  if (out_len == 0) {
      return;
  }
  std::uint64_t output_block_counter = seek / 64;
  std::size_t offset_within_block = seek % 64;
  std::uint8_t wide_buf[64];
  if(offset_within_block) {
    compress_xof(self->input_cv, self->block, self->block_len, output_block_counter, self->flags | ROOT, wide_buf);
    const std::size_t available_bytes = 64 - offset_within_block;
    const std::size_t bytes = out_len > available_bytes ? available_bytes : out_len;
    std::memcpy(out, wide_buf + offset_within_block, bytes);
    out += bytes;
    out_len -= bytes;
    output_block_counter += 1;
  }
  if(out_len / 64) {
    xof_many(self->input_cv, self->block, self->block_len, output_block_counter, self->flags | ROOT, out, out_len / 64);
  }
  output_block_counter += out_len / 64;
  out += out_len & -64UZ;
  out_len -= out_len & -64UZ;
  if(out_len) {
    compress_xof(self->input_cv, self->block, self->block_len, output_block_counter, self->flags | ROOT, wide_buf);
    std::memcpy(out, wide_buf, out_len);
  }
}

inline void chunk_state_update(chunk_state *self, const std::uint8_t *input,
                               std::size_t input_len) {
  if (self->buf_len > 0) {
    std::size_t take = chunk_state_fill_buf(self, input, input_len);
    input += take;
    input_len -= take;
    if (input_len > 0) {
      compress_in_place(
          self->cv, self->buf, block_length, self->chunk_counter,
          self->flags | chunk_state_maybe_start_flag(self));
      self->blocks_compressed += 1;
      self->buf_len = 0;
      containers::copy(
        containers::repeat_n(bounded::constant<block_length>, std::uint8_t(0)),
        self->buf
      );
    }
  }

  while (input_len > block_length) {
    compress_in_place(self->cv, input, block_length,
                             self->chunk_counter,
                             self->flags | chunk_state_maybe_start_flag(self));
    self->blocks_compressed += 1;
    input += block_length;
    input_len -= block_length;
  }

  chunk_state_fill_buf(self, input, input_len);
}

inline output_t chunk_state_output(const chunk_state *self) {
  std::uint8_t block_flags =
      self->flags | chunk_state_maybe_start_flag(self) | CHUNK_END;
  return make_output(self->cv, self->buf, self->buf_len, self->chunk_counter,
                     block_flags);
}

inline output_t parent_output(const std::uint8_t block[block_length],
                              const std::uint32_t key[8], std::uint8_t flags) {
  return make_output(key, block, block_length, 0, flags | PARENT);
}

// Largest power of two less than or equal to x. As a special case, returns 1
// when x is 0. 
inline std::uint64_t round_down_to_power_of_2(std::uint64_t x) {
  return std::bit_floor(x | 1);
}

// Given some input larger than one chunk, return the number of bytes that
// should go in the left subtree. This is the largest power-of-2 number of
// chunks that leaves at least 1 byte for the right subtree.
inline std::size_t left_subtree_len(std::size_t input_len) {
  // Subtract 1 to reserve at least one byte for the right side. input_len
  // should always be greater than chunk_length.
  std::size_t full_chunks = (input_len - 1) / chunk_length;
  return round_down_to_power_of_2(full_chunks) * chunk_length;
}

// Use SIMD parallelism to hash up to MAX_SIMD_DEGREE chunks at the same time
// on a single thread. Write out the chunk chaining values and return the
// number of chunks hashed. These chunks are never the root and never empty;
// those cases use a different codepath.
inline std::size_t compress_chunks_parallel(const std::uint8_t *input, std::size_t input_len,
                                       const std::uint32_t key[8],
                                       std::uint64_t chunk_counter, std::uint8_t flags,
                                       std::uint8_t *out) {
  assert(0 < input_len);
  assert(input_len <= MAX_SIMD_DEGREE * chunk_length);

  const std::uint8_t *chunks_array[MAX_SIMD_DEGREE];
  std::size_t input_position = 0;
  std::size_t chunks_array_len = 0;
  while (input_len - input_position >= chunk_length) {
    chunks_array[chunks_array_len] = &input[input_position];
    input_position += chunk_length;
    chunks_array_len += 1;
  }

  hash_many(chunks_array, chunks_array_len,
                   chunk_length / block_length, key, chunk_counter,
                   true, flags, CHUNK_START, CHUNK_END, out);

  // Hash the remaining partial chunk, if there is one. Note that the empty
  // chunk (meaning the empty message) is a different codepath.
  if (input_len > input_position) {
    std::uint64_t counter = chunk_counter + static_cast<std::uint64_t>(chunks_array_len);
    chunk_state chunk_state;
    chunk_state_init(&chunk_state, key, flags);
    chunk_state.chunk_counter = counter;
    chunk_state_update(&chunk_state, &input[input_position],
                       input_len - input_position);
    output_t output = chunk_state_output(&chunk_state);
    output_chaining_value(&output, &out[chunks_array_len * output_length]);
    return chunks_array_len + 1;
  } else {
    return chunks_array_len;
  }
}

// Use SIMD parallelism to hash up to MAX_SIMD_DEGREE parents at the same time
// on a single thread. Write out the parent chaining values and return the
// number of parents hashed. (If there's an odd input chaining value left over,
// return it as an additional output.) These parents are never the root and
// never empty; those cases use a different codepath.
inline std::size_t compress_parents_parallel(const std::uint8_t *child_chaining_values,
                                        std::size_t num_chaining_values,
                                        const std::uint32_t key[8], std::uint8_t flags,
                                        std::uint8_t *out) {
  assert(2 <= num_chaining_values);
  assert(num_chaining_values <= 2 * MAX_SIMD_DEGREE_OR_2);

  const std::uint8_t *parents_array[MAX_SIMD_DEGREE_OR_2];
  std::size_t parents_array_len = 0;
  while (num_chaining_values - (2 * parents_array_len) >= 2) {
    parents_array[parents_array_len] =
        &child_chaining_values[2 * parents_array_len * output_length];
    parents_array_len += 1;
  }

  hash_many(parents_array, parents_array_len, 1, key,
                   0, // Parents always use counter 0.
                   false, flags | PARENT,
                   0, // Parents have no start flags.
                   0, // Parents have no end flags.
                   out);

  // If there's an odd child left over, it becomes an output.
  if (num_chaining_values > 2 * parents_array_len) {
    std::memcpy(&out[parents_array_len * output_length],
           &child_chaining_values[2 * parents_array_len * output_length],
           output_length);
    return parents_array_len + 1;
  } else {
    return parents_array_len;
  }
}

// The wide helper function returns (writes out) an array of chaining values
// and returns the length of that array. The number of chaining values returned
// is the dynamically detected SIMD degree, at most MAX_SIMD_DEGREE. Or fewer,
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
std::size_t compress_subtree_wide(const std::uint8_t *input, std::size_t input_len,
                                    const std::uint32_t key[8],
                                    std::uint64_t chunk_counter, std::uint8_t flags,
                                    std::uint8_t *out, bool use_tbb) {
  // Note that the single chunk case does *not* bump the SIMD degree up to 2
  // when it is 1. If this implementation adds multi-threading in the future,
  // this gives us the option of multi-threading even the 2-chunk case, which
  // can help performance on smaller platforms.
  if (input_len <= simd_degree() * chunk_length) {
    return compress_chunks_parallel(input, input_len, key, chunk_counter, flags,
                                    out);
  }

  // With more than simd_degree chunks, we need to recurse. Start by dividing
  // the input into left and right subtrees. (Note that this is only optimal
  // as long as the SIMD degree is a power of 2. If we ever get a SIMD degree
  // of 3 or something, we'll need a more complicated strategy.)
  std::size_t left_input_len = left_subtree_len(input_len);
  std::size_t right_input_len = input_len - left_input_len;
  const std::uint8_t *right_input = &input[left_input_len];
  std::uint64_t right_chunk_counter =
      chunk_counter + static_cast<std::uint64_t>(left_input_len / chunk_length);

  // Make space for the child outputs. Here we use MAX_SIMD_DEGREE_OR_2 to
  // account for the special case of returning 2 outputs when the SIMD degree
  // is 1.
  std::uint8_t cv_array[2 * MAX_SIMD_DEGREE_OR_2 * output_length];
  std::size_t degree = simd_degree();
  if (left_input_len > chunk_length && degree == 1) {
    // The special case: We always use a degree of at least two, to make
    // sure there are two outputs. Except, as noted above, at the chunk
    // level, where we allow degree=1. (Note that the 1-chunk-input case is
    // a different codepath.)
    degree = 2;
  }
  std::uint8_t *right_cvs = &cv_array[degree * output_length];

  // Recurse!
  auto left_n = -1UZ;
  auto right_n = -1UZ;

#if defined(BLAKE3_USE_TBB)
  compress_subtree_wide_join_tbb(
      key, flags, use_tbb,
      // left-hand side
      input, left_input_len, chunk_counter, cv_array, &left_n,
      // right-hand side
      right_input, right_input_len, right_chunk_counter, right_cvs, &right_n);
#else
  left_n = compress_subtree_wide(
      input, left_input_len, key, chunk_counter, flags, cv_array, use_tbb);
  right_n = compress_subtree_wide(right_input, right_input_len, key,
                                         right_chunk_counter, flags, right_cvs,
                                         use_tbb);
#endif // BLAKE3_USE_TBB

  // The special case again. If simd_degree=1, then we'll have left_n=1 and
  // right_n=1. Rather than compressing them into a single output, return
  // them directly, to make sure we always have at least two outputs.
  if (left_n == 1) {
    std::memcpy(out, cv_array, 2 * output_length);
    return 2;
  }

  // Otherwise, do one layer of parent node compression.
  std::size_t num_chaining_values = left_n + right_n;
  return compress_parents_parallel(cv_array, num_chaining_values, key, flags,
                                   out);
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
inline void
compress_subtree_to_parent_node(const std::uint8_t *input, std::size_t input_len,
                                const std::uint32_t key[8], std::uint64_t chunk_counter,
                                std::uint8_t flags, std::uint8_t out[2 * output_length],
                                bool use_tbb) {
  assert(input_len > chunk_length);

  std::uint8_t cv_array[MAX_SIMD_DEGREE_OR_2 * output_length];
  std::size_t num_cvs = compress_subtree_wide(input, input_len, key,
                                                chunk_counter, flags, cv_array, use_tbb);
  assert(num_cvs <= MAX_SIMD_DEGREE_OR_2);
  // The following loop never executes when MAX_SIMD_DEGREE_OR_2 is 2, because
  // as we just asserted, num_cvs will always be <=2 in that case. But GCC
  // (particularly GCC 8.5) can't tell that it never executes, and if NDEBUG is
  // set then it emits incorrect warnings here. We tried a few different
  // hacks to silence these, but in the end our hacks just produced different
  // warnings (see https://github.com/BLAKE3-team/BLAKE3/pull/380). Out of
  // desperation, we ifdef out this entire loop when we know it's not needed.
#if MAX_SIMD_DEGREE_OR_2 > 2
  // If MAX_SIMD_DEGREE_OR_2 is greater than 2 and there's enough input,
  // compress_subtree_wide() returns more than 2 chaining values. Condense
  // them into 2 by forming parent nodes repeatedly.
  std::uint8_t out_array[MAX_SIMD_DEGREE_OR_2 * output_length / 2];
  while (num_cvs > 2) {
    num_cvs =
        compress_parents_parallel(cv_array, num_cvs, key, flags, out_array);
    std::memcpy(cv_array, out_array, num_cvs * output_length);
  }
#endif
  std::memcpy(out, cv_array, 2 * output_length);
}

inline void load_key_words(const std::uint8_t key[key_length],
                           std::uint32_t key_words[8]) {
  key_words[0] = load32(&key[0 * 4]);
  key_words[1] = load32(&key[1 * 4]);
  key_words[2] = load32(&key[2 * 4]);
  key_words[3] = load32(&key[3 * 4]);
  key_words[4] = load32(&key[4 * 4]);
  key_words[5] = load32(&key[5 * 4]);
  key_words[6] = load32(&key[6 * 4]);
  key_words[7] = load32(&key[7 * 4]);
}

inline void hasher_init_base(hasher *self, const std::uint32_t key[8],
                             std::uint8_t flags) {
  std::memcpy(self->key, key, key_length);
  chunk_state_init(&self->chunk, key, flags);
  self->cv_stack_len = 0;
}

export auto hasher_init(hasher *self) -> void { hasher_init_base(self, iv, 0); }

export auto hasher_init_keyed(hasher *self,
                              const std::uint8_t key[key_length]) -> void {
  std::uint32_t key_words[8];
  load_key_words(key, key_words);
  hasher_init_base(self, key_words, KEYED_HASH);
}

// As described in hasher_push_cv() below, we do "lazy merging", delaying
// merges until right before the next CV is about to be added. This is
// different from the reference implementation. Another difference is that we
// aren't always merging 1 chunk at a time. Instead, each CV might represent
// any power-of-two number of chunks, as long as the smaller-above-larger stack
// order is maintained. Instead of the "count the trailing 0-bits" algorithm
// described in the spec, we use a "count the total number of 1-bits" variant
// that doesn't require us to retain the subtree size of the CV on top of the
// stack. The principle is the same: each CV that should remain in the stack is
// represented by a 1-bit in the total number of chunks (or bytes) so far.
inline void hasher_merge_cv_stack(hasher *self, std::uint64_t total_len) {
  std::size_t post_merge_stack_len = static_cast<std::size_t>(std::popcount(total_len));
  while (self->cv_stack_len > post_merge_stack_len) {
    std::uint8_t *parent_node =
        &self->cv_stack[(self->cv_stack_len - 2) * output_length];
    output_t output = parent_output(parent_node, self->key, self->chunk.flags);
    output_chaining_value(&output, parent_node);
    self->cv_stack_len -= 1;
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
// compress_subtree_to_parent_node(). That function always returns the top
// *two* chaining values of the subtree it's compressing. We then do lazy
// merging with each of them separately, so that the second CV will always
// remain unmerged. (That also helps us support extendable output when we're
// hashing an input all-at-once.)
inline void hasher_push_cv(hasher *self, std::uint8_t new_cv[output_length],
                           std::uint64_t chunk_counter) {
  hasher_merge_cv_stack(self, chunk_counter);
  std::memcpy(&self->cv_stack[self->cv_stack_len * output_length], new_cv,
         output_length);
  self->cv_stack_len += 1;
}

inline void hasher_update_base(hasher *self, const void *input,
                                      std::size_t input_len, bool use_tbb) {
  // Explicitly checking for zero avoids causing UB by passing a null pointer
  // to std::memcpy. This comes up in practice with things like:
  //   std::vector<std::uint8_t> v;
  //   hasher_update(&hasher, v.data(), v.size());
  if (input_len == 0) {
    return;
  }

  const std::uint8_t *input_bytes = static_cast<const std::uint8_t *>(input);

  // If we have some partial chunk bytes in the internal chunk_state, we need
  // to finish that chunk first.
  if (chunk_state_len(&self->chunk) > 0) {
    std::size_t take = chunk_length - chunk_state_len(&self->chunk);
    if (take > input_len) {
      take = input_len;
    }
    chunk_state_update(&self->chunk, input_bytes, take);
    input_bytes += take;
    input_len -= take;
    // If we've filled the current chunk and there's more coming, finalize this
    // chunk and proceed. In this case we know it's not the root.
    if (input_len > 0) {
      output_t output = chunk_state_output(&self->chunk);
      std::uint8_t chunk_cv[32];
      output_chaining_value(&output, chunk_cv);
      hasher_push_cv(self, chunk_cv, self->chunk.chunk_counter);
      chunk_state_reset(&self->chunk, self->key, self->chunk.chunk_counter + 1);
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
    std::size_t subtree_len = round_down_to_power_of_2(input_len);
    std::uint64_t count_so_far = self->chunk.chunk_counter * chunk_length;
    // Shrink the subtree_len until it evenly divides the count so far. We know
    // that subtree_len itself is a power of 2, so we can use a bitmasking
    // trick instead of an actual remainder operation. (Note that if the caller
    // consistently passes power-of-2 inputs of the same size, as is hopefully
    // typical, this loop condition will always fail, and subtree_len will
    // always be the full length of the input.)
    //
    // An aside: We don't have to shrink subtree_len quite this much. For
    // example, if count_so_far is 1, we could pass 2 chunks to
    // compress_subtree_to_parent_node. Since we'll get 2 CVs back, we'll still
    // get the right answer in the end, and we might get to use 2-way SIMD
    // parallelism. The problem with this optimization, is that it gets us
    // stuck always hashing 2 chunks. The total number of chunks will remain
    // odd, and we'll never graduate to higher degrees of parallelism. See
    // https://github.com/BLAKE3-team/BLAKE3/issues/69.
    while (((static_cast<std::uint64_t>(subtree_len - 1)) & count_so_far) != 0) {
      subtree_len /= 2;
    }
    // The shrunken subtree_len might now be 1 chunk long. If so, hash that one
    // chunk by itself. Otherwise, compress the subtree into a pair of CVs.
    std::uint64_t subtree_chunks = subtree_len / chunk_length;
    if (subtree_len <= chunk_length) {
      chunk_state chunk_state;
      chunk_state_init(&chunk_state, self->key, self->chunk.flags);
      chunk_state.chunk_counter = self->chunk.chunk_counter;
      chunk_state_update(&chunk_state, input_bytes, subtree_len);
      output_t output = chunk_state_output(&chunk_state);
      std::uint8_t cv[output_length];
      output_chaining_value(&output, cv);
      hasher_push_cv(self, cv, chunk_state.chunk_counter);
    } else {
      // This is the high-performance happy path, though getting here depends
      // on the caller giving us a long enough input.
      std::uint8_t cv_pair[2 * output_length];
      compress_subtree_to_parent_node(input_bytes, subtree_len, self->key,
                                      self->chunk.chunk_counter,
                                      self->chunk.flags, cv_pair, use_tbb);
      hasher_push_cv(self, cv_pair, self->chunk.chunk_counter);
      hasher_push_cv(self, &cv_pair[output_length],
                     self->chunk.chunk_counter + (subtree_chunks / 2));
    }
    self->chunk.chunk_counter += subtree_chunks;
    input_bytes += subtree_len;
    input_len -= subtree_len;
  }

  // If there's any remaining input less than a full chunk, add it to the chunk
  // state. In that case, also do a final merge loop to make sure the subtree
  // stack doesn't contain any unmerged pairs. The remaining input means we
  // know these merges are non-root. This merge loop isn't strictly necessary
  // here, because hasher_push_chunk_cv already does its own merge loop, but it
  // simplifies hasher_finalize below.
  if (input_len > 0) {
    chunk_state_update(&self->chunk, input_bytes, input_len);
    hasher_merge_cv_stack(self, self->chunk.chunk_counter);
  }
}

export auto hasher_update(hasher *self, const void *input,
                          std::size_t input_len) -> void {
  bool use_tbb = false;
  hasher_update_base(self, input, input_len, use_tbb);
}

#if defined(BLAKE3_USE_TBB)
export auto hasher_update_tbb(hasher *self, const void *input,
                              std::size_t input_len) -> void {
  bool use_tbb = true;
  hasher_update_base(self, input, input_len, use_tbb);
}
#endif // BLAKE3_USE_TBB

export auto hasher_finalize_seek(const hasher *self, std::uint64_t seek,
                                 std::uint8_t *out, std::size_t out_len) -> void {
  // Explicitly checking for zero avoids causing UB by passing a null pointer
  // to std::memcpy. This comes up in practice with things like:
  //   std::vector<std::uint8_t> v;
  //   hasher_finalize(&hasher, v.data(), v.size());
  if (out_len == 0) {
    return;
  }

  // If the subtree stack is empty, then the current chunk is the root.
  if (self->cv_stack_len == 0) {
    output_t output = chunk_state_output(&self->chunk);
    output_root_bytes(&output, seek, out, out_len);
    return;
  }
  // If there are any bytes in the chunk state, finalize that chunk and do a
  // roll-up merge between that chunk hash and every subtree in the stack. In
  // this case, the extra merge loop at the end of hasher_update
  // guarantees that none of the subtrees in the stack need to be merged with
  // each other first. Otherwise, if there are no bytes in the chunk state,
  // then the top of the stack is a chunk hash, and we start the merge from
  // that.
  output_t output;
  std::size_t cvs_remaining;
  if (chunk_state_len(&self->chunk) > 0) {
    cvs_remaining = self->cv_stack_len;
    output = chunk_state_output(&self->chunk);
  } else {
    // There are always at least 2 CVs in the stack in this case.
    cvs_remaining = self->cv_stack_len - 2;
    output = parent_output(&self->cv_stack[cvs_remaining * 32], self->key,
                           self->chunk.flags);
  }
  while (cvs_remaining > 0) {
    cvs_remaining -= 1;
    std::uint8_t parent_block[block_length];
    std::memcpy(parent_block, &self->cv_stack[cvs_remaining * 32], 32);
    output_chaining_value(&output, &parent_block[32]);
    output = parent_output(parent_block, self->key, self->chunk.flags);
  }
  output_root_bytes(&output, seek, out, out_len);
}

export auto hasher_finalize(const hasher *self, std::uint8_t *out,
  std::size_t out_len) -> void {
  hasher_finalize_seek(self, 0, out, out_len);
}

export auto hasher_reset(hasher *self) -> void {
  chunk_state_reset(&self->chunk, self->key, 0);
  self->cv_stack_len = 0;
}

export auto hasher_init_derive_key_raw(hasher *self, const void *context,
  std::size_t context_len) -> void {
hasher context_hasher;
hasher_init_base(&context_hasher, iv, DERIVE_KEY_CONTEXT);
hasher_update(&context_hasher, context, context_len);
std::uint8_t context_key[key_length];
hasher_finalize(&context_hasher, context_key, key_length);
std::uint32_t context_key_words[8];
load_key_words(context_key, context_key_words);
hasher_init_base(self, context_key_words, DERIVE_KEY_MATERIAL);
}

export auto hasher_init_derive_key(hasher *self, const char *context) -> void {
hasher_init_derive_key_raw(self, context, std::char_traits<char>::length(context));
}

} // namespace blake3