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

static auto hex_char_value(char const c) -> bounded::integer<0, 15> {
	switch (c) {
		case '0': return 0_bi;
		case '1': return 1_bi;
		case '2': return 2_bi;
		case '3': return 3_bi;
		case '4': return 4_bi;
		case '5': return 5_bi;
		case '6': return 6_bi;
		case '7': return 7_bi;
		case '8': return 8_bi;
		case '9': return 9_bi;
		case 'a': return 10_bi;
		case 'b': return 11_bi;
		case 'c': return 12_bi;
		case 'd': return 13_bi;
		case 'e': return 14_bi;
		case 'f': return 15_bi;
		default: throw std::runtime_error("Invalid hex char.");
	}
}

static int parse_key(containers::string_view const hex_key, containers::span<std::byte> out) {
	if (containers::size(hex_key) != 64_bi) {
		std::println(
			std::cerr,
			"Expected a 64-char hexadecimal key, got {} chars.",
			containers::size(hex_key)
		);
		return 1;
	}
	for (auto const n : containers::integer_range(32_bi)) {
		auto const first = hex_char_value(hex_key[n * 2_bi]);
		auto const second = hex_char_value(hex_key[n * 2_bi + 1_bi]);
		out[n] = std::byte(first * 16_bi + second);
	}
	return 0;
}

enum class hasher_mode {
	regular,
	key,
	derive_key,
};

int main(int argc, char ** argv) {
	std::size_t out_len = blake3::output_length;
	blake3::key_t key;
	auto context = ""_sv;
	auto mode = hasher_mode::regular;
	while (argc > 1) {
		if (argc <= 2) {
			std::println(std::cerr, "Odd number of arguments.");
			return 1;
		}
		auto const argv_1 = containers::string_view(argv[1]);
		if ("--length"_sv == argv_1) {
			char * endptr = NULL;
			errno = 0;
			unsigned long long out_len_ll = strtoull(argv[2], &endptr, 10);
			if (errno != 0 || out_len_ll > SIZE_MAX || endptr == argv[2] || *endptr != 0) {
				std::println(std::cerr, "Bad length argument.");
				return 1;
			}
			out_len = static_cast<std::size_t>(out_len_ll);
		} else if ("--keyed"_sv == argv_1) {
			mode = hasher_mode::key;
			int ret = parse_key(containers::string_view(argv[2]), key);
			if (ret != 0) {
				return ret;
			}
		} else if ("--derive-key"_sv == argv_1) {
			mode = hasher_mode::derive_key;
			context = containers::string_view(argv[2]);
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
	auto buf = static_cast<std::byte *>(malloc(buf_capacity));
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

	int const mask = blake3::get_cpu_features();
	int feature = 0;
	do {
		std::println(std::cerr, "Testing 0x{:08X}", static_cast<unsigned>(feature));
		blake3::set_cpu_feature_for_tests(feature);
		auto hasher = [&]{
			switch (mode) {
				case hasher_mode::regular: return blake3::hasher();
				case hasher_mode::key: return blake3::hasher::make_keyed(key);
				case hasher_mode::derive_key: return blake3::hasher::make_derived_keyed(context);
			}
		}();

		hasher.update(containers::span(
			buf,
			bounded::assume_in_range<containers::array_size_type<std::byte>>(buf_len)
		));

		/* TODO: An incremental output reader API to avoid this allocation. */
		auto out = containers::vector<std::byte>(containers::repeat_n(bounded::integer(out_len), std::byte(0x00)));
		hasher.finalize(out);
		for (auto const value : out) {
			std::print("{:02x}", unsigned(value));
		}
		std::println();
		feature = (feature - mask) & mask;
	} while (feature != 0);
	free(buf);
	return 0;
}
