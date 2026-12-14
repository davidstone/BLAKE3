/*
 * This main file is intended for testing via `make test`. It does not build in
 * other settings. See README.md in this directory for examples of how to build
 * C code.
 */

#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

import blake3.blake3;
import blake3.constants;
import blake3.get_cpu_features;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;
using namespace containers::string_literals;

#define HASH_MODE 0
#define KEYED_HASH_MODE 1
#define DERIVE_KEY_MODE 2

static void hex_char_value(char c, std::uint8_t *value, bool *valid) {
  if ('0' <= c && c <= '9') {
    *value = static_cast<std::uint8_t>(c - '0');
    *valid = true;
  } else if ('a' <= c && c <= 'f') {
    *value = static_cast<std::uint8_t>(10 + c - 'a');
    *valid = true;
  } else {
    *valid = false;
  }
}

static int parse_key(containers::string_view const hex_key, std::uint8_t out[blake3::key_length]) {
  if (containers::size(hex_key) != 64_bi) {
    std::println(
      std::cerr,
      "Expected a 64-char hexadecimal key, got {} chars.",
      containers::size(hex_key)
    );
    return 1;
  }
  for (auto const n : containers::integer_range(64_bi)) {
    std::uint8_t value;
    bool valid;
    hex_char_value(hex_key[n], &value, &valid);
    if (!valid) {
      std::println(std::cerr, "Invalid hex char.");
      return 1;
    }
    if (n % 2_bi == 0) {
      out[std::size_t(n / 2_bi)] = 0;
      value <<= 4;
    }
    out[std::size_t(n / 2_bi)] += value;
  }
  return 0;
}

int main(int argc, char **argv) {
  std::size_t out_len = blake3::output_length;
  std::uint8_t key[blake3::key_length];
  char const *context = "";
  std::uint8_t mode = HASH_MODE;
  while (argc > 1) {
    if (argc <= 2) {
      std::println(std::cerr, "Odd number of arguments.");
      return 1;
    }
    auto const argv_1 = containers::string_view(argv[1]);
    if ("--length"_sv == argv_1) {
      char *endptr = NULL;
      errno = 0;
      unsigned long long out_len_ll = strtoull(argv[2], &endptr, 10);
      if (errno != 0 || out_len_ll > SIZE_MAX || endptr == argv[2] ||
          *endptr != 0) {
            std::println(std::cerr, "Bad length argument.");
        return 1;
      }
      out_len = static_cast<std::size_t>(out_len_ll);
    } else if ("--keyed"_sv == argv_1) {
      mode = KEYED_HASH_MODE;
      int ret = parse_key(containers::string_view(argv[2]), key);
      if (ret != 0) {
        return ret;
      }
    } else if ("--derive-key"_sv == argv_1) {
      mode = DERIVE_KEY_MODE;
      context = argv[2];
    } else {
      std::println(std::cerr, "Unknown flag.");
      return 1;
    }
    argc -= 2;
    argv += 2;
  }

  /*
   * We're going to hash the input multiple times, so we need to buffer it all.
   * This is just for test cases, so go ahead and assume that the input is less
   * than 1 MiB.
   */
  std::size_t buf_capacity = 1 << 20;
  auto buf = static_cast<std::uint8_t *>(malloc(buf_capacity));
  assert(buf != NULL);
  std::size_t buf_len = 0;
  while (1) {
    std::size_t n = fread(&buf[buf_len], 1, buf_capacity - buf_len, stdin);
    if (n == 0) {
      break;
    }
    buf_len += n;
    assert(buf_len < buf_capacity);
  }

  const int mask = blake3::get_cpu_features();
  int feature = 0;
  do {
    std::println(std::cerr, "Testing 0x{:08X}", static_cast<unsigned>(feature));
    blake3::set_cpu_feature_for_tests(feature);
    blake3::hasher hasher;
    switch (mode) {
    case HASH_MODE:
      blake3::hasher_init(&hasher);
      break;
    case KEYED_HASH_MODE:
      blake3::hasher_init_keyed(&hasher, key);
      break;
    case DERIVE_KEY_MODE:
      blake3::hasher_init_derive_key(&hasher, context);
      break;
    default:
      abort();
    }

    blake3::hasher_update(&hasher, buf, buf_len);

    /* TODO: An incremental output reader API to avoid this allocation. */
    auto out = static_cast<std::uint8_t *>(malloc(out_len));
    if (out_len > 0 && out == NULL) {
      std::println(std::cerr, "malloc() failed.");
      return 1;
    }
    blake3::hasher_finalize(&hasher, out, out_len);
    for (std::size_t i = 0; i < out_len; i++) {
      printf("%02x", out[i]);
    }
    printf("\n");
    free(out);
    feature = (feature - mask) & mask;
  } while (feature != 0);
  free(buf);
  return 0;
}
