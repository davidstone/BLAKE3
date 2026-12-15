module;

#include <doctest/doctest.h>

export module blake3.test;

import blake3.blake3;
import blake3.constants;
import blake3.get_cpu_features;

import bounded;
import containers;
import nlohmann.json;
import std_module;

using namespace bounded::literal;

using input_length_t = containers::array_size_type<std::byte>;

// Fill the input with a repeating byte pattern. We use a cycle length of 251,
// because that's the largest prime number less than 256. This makes it
// unlikely that swapping any two adjacent input blocks or chunks will give the
// same answer.
auto make_test_input(input_length_t const length) -> containers::dynamic_array<std::byte> {
	return containers::dynamic_array(containers::transform(
		containers::integer_range(length),
		[](auto const index) { return std::byte(index % 251_bi); }
	));
}

auto to_key(containers::string_view const str) -> blake3::key_t {
	if (containers::size(str) != blake3::key_t::size()) {
		throw std::runtime_error(std::format(
			"Expected a {}-byte key, got {} bytes",
			blake3::key_t::size(),
			str.size()
		));
	}
	auto key = blake3::key_t();
	containers::uninitialized_copy_no_overlap(
		containers::transform(str, bounded::construct<std::byte>),
		containers::begin(key)
	);
	return key;
}

auto finalize_to_hex(blake3::hasher const & hasher, input_length_t const length) -> containers::string {
	auto out = containers::dynamic_array(containers::repeat_n(
		length,
		std::byte(0x00)
	));
	hasher.finalize(out);
	return containers::string(containers::join(
		containers::transform(out, [](std::byte const b) {
			return std::format("{:02x}", unsigned(b));
		})
	));
}

// Run the test with every subset of the CPU features available on this machine
auto for_each_cpu_feature(auto const function) -> void {
	static auto const supported = blake3::get_cpu_features();
	for (auto const sse2 : {false, true}) {
		if (!supported.sse2 and sse2) {
			continue;
		}
		CAPTURE(sse2);
		for (auto const sse41 : {false, true}) {
			if (!supported.sse41 and sse41) {
				continue;
			}
			CAPTURE(sse41);
			for (auto const avx2 : {false, true}) {
				if (!supported.avx2 and avx2) {
					continue;
				}
				CAPTURE(avx2);
				for (auto const avx512 : {false, true}) {
					if (!supported.avx512 and avx512) {
						continue;
					}
					CAPTURE(avx512);
					blake3::set_cpu_feature_for_tests(blake3::cpu_features{
						.sse2 = sse2,
						.sse41 = sse41,
						.avx2 = avx2,
						.avx512 = avx512,
					});
					function();
				}
			}
		}
	}
}

auto check_mode(char const * const mode, auto const make_hasher) -> void {
	auto const vectors = nlohmann::json::parse(
		std::ifstream(BLAKE3_TEST_VECTORS_PATH)
	);
	auto const & cases = vectors.at("cases");
	REQUIRE(!cases.empty());
	for (auto const & test_case : cases) {
		auto const input_len = bounded::check_in_range<input_length_t>(
			test_case.at("input_len").get<std::size_t>()
		);
		auto const input = make_test_input(input_len);
		auto const expected_xof = containers::string_view(
			test_case.at(mode).get<std::string_view>()
		);
		auto const expected = containers::string_view(
			containers::take(expected_xof, 2_bi * bounded::constant<blake3::output_length>)
		);
		for_each_cpu_feature([&] {
			CAPTURE(input_len);
			auto hasher = make_hasher(vectors);
			hasher.update(input);
			CHECK(finalize_to_hex(hasher, bounded::constant<blake3::output_length>) == expected);
			CHECK(finalize_to_hex(hasher, containers::size(expected_xof) / 2_bi) == expected_xof);
		});
	}
}

TEST_CASE("hash") {
	check_mode("hash", [](nlohmann::json const &) {
		return blake3::hasher();
	});
}

TEST_CASE("keyed_hash") {
	check_mode("keyed_hash", [](nlohmann::json const & vectors) {
		return blake3::hasher::make_keyed(
			to_key(vectors.at("key").get<std::string_view>())
		);
	});
}

TEST_CASE("derive_key") {
	check_mode("derive_key", [](nlohmann::json const & vectors) {
		return blake3::hasher::make_derived_keyed(
			containers::string_view(vectors.at("context_string").get<std::string_view>())
		);
	});
}
