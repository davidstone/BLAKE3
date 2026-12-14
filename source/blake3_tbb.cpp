module;

#if defined(BLAKE3_USE_TBB)

#include <cstddef>
#include <cstdint>

#include <oneapi/tbb/parallel_invoke.h>

#endif // defined(BLAKE3_USE_TBB)

export module blake3.tbb;

#if defined(BLAKE3_USE_TBB)

namespace blake3{

export void compress_subtree_wide_join_tbb(
    // shared params
    const std::uint32_t key[8], std::uint8_t flags, bool use_tbb,
    // left-hand side params
    const std::uint8_t *l_input, std::size_t l_input_len, std::uint64_t l_chunk_counter,
    std::uint8_t *l_cvs, std::size_t *l_n,
    // right-hand side params
    const std::uint8_t *r_input, std::size_t r_input_len, std::uint64_t r_chunk_counter,
    std::uint8_t *r_cvs, std::size_t *r_n) noexcept {
  auto left = [&] noexcept {
    *l_n = compress_subtree_wide(
        l_input,
        l_input_len,
        key,
        l_chunk_counter,
        flags,
        l_cvs,
        use_tbb
      );
  };
  auto right = [&] noexcept {
    *r_n = compress_subtree_wide(
      r_input,
      r_input_len,
      key,
      r_chunk_counter,
      flags,
      r_cvs,
      use_tbb
    );
  };
  if (!use_tbb) {
    left();
    right();
    return;
  }

  oneapi::tbb::parallel_invoke(left, right);
}

} // namespace blake3

#endif // defined(BLAKE3_USE_TBB)