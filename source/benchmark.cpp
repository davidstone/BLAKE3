module;

#include <benchmark/benchmark.h>

#include <unistd.h>

export module blake3.benchmark;

import blake3.avx2_cxx;
import blake3.avx512_cxx;
import blake3.blake3;
import blake3.constants;
import blake3.portable;
import blake3.sse2_cxx;
import blake3.sse41_cxx;
import blake3.x86_asm;

import bounded;
import containers;
import numeric_traits;
import std_module;

using namespace bounded::literal;
using namespace containers::string_literals;

using compress_in_place_function = decltype(blake3::compress_in_place_portable);
using compress_xof_function = decltype(blake3::compress_xof_portable);
using hash_many_function = decltype(blake3::hash_many_portable);

constexpr auto kib = 1024_bi;

enum class isa {
	portable,
	sse2_asm,
	sse2_cxx,
	sse41_asm,
	sse41_cxx,
	avx2_asm,
	avx2_cxx,
	avx512_asm,
	avx512_cxx,
};

template<>
constexpr auto numeric_traits::min_value<isa> = isa::portable;

template<>
constexpr auto numeric_traits::max_value<isa> = isa::avx512_cxx;

constexpr auto to_string(isa const kind) -> containers::string_view {
	switch (kind) {
		case isa::portable: return "portable"_sv;
		case isa::sse2_asm: return "sse2_asm"_sv;
		case isa::sse2_cxx: return "sse2_cxx"_sv;
		case isa::sse41_asm: return "sse41_asm"_sv;
		case isa::sse41_cxx: return "sse41_cxx"_sv;
		case isa::avx2_asm: return "avx2_asm"_sv;
		case isa::avx2_cxx: return "avx2_cxx"_sv;
		case isa::avx512_asm: return "avx512_asm"_sv;
		case isa::avx512_cxx: return "avx512_cxx"_sv;
	}
}

template<>
struct std::formatter<isa> : private std::formatter<containers::string_view> {
	constexpr auto parse(std::format_parse_context & context) {
		return context.begin();
	}

	constexpr auto format(isa const value, auto & context) const {
		return std::formatter<containers::string_view>::format(
			to_string(value),
			context
		);
	}
};

constexpr auto supported(isa const kind) -> bool {
	switch (kind) {
		case isa::portable:
			return true;
		case isa::sse2_asm:
		case isa::sse2_cxx:
			return __builtin_cpu_supports("sse2");
		case isa::sse41_asm:
		case isa::sse41_cxx:
			return __builtin_cpu_supports("sse4.1");
		case isa::avx2_asm:
		case isa::avx2_cxx:
			return __builtin_cpu_supports("avx2");
		case isa::avx512_asm:
		case isa::avx512_cxx:
			return
				__builtin_cpu_supports("avx512f") and
				__builtin_cpu_supports("avx512vl");
	}
}

using simd_degree_t = bounded::integer<1, 16>;
constexpr auto simd_degree(isa const kind) -> simd_degree_t {
	switch (kind) {
		case isa::portable:
			return 1_bi;
		case isa::sse2_asm:
		case isa::sse2_cxx:
		case isa::sse41_asm:
		case isa::sse41_cxx:
			return 4_bi;
		case isa::avx2_asm:
		case isa::avx2_cxx:
			return 8_bi;
		case isa::avx512_asm:
		case isa::avx512_cxx:
			return 16_bi;
	}
}
constexpr auto max_simd_degree = numeric_traits::max_value<simd_degree_t>;

constexpr auto compress_in_place_kernel(
	isa const kind
) -> compress_in_place_function * {
	switch (kind) {
		case isa::portable: return blake3::compress_in_place_portable;
		case isa::sse2_asm: return blake3::compress_in_place_sse2_asm;
		case isa::sse2_cxx: return blake3::compress_in_place_sse2_cxx;
		case isa::sse41_asm: return blake3::compress_in_place_sse41_asm;
		case isa::sse41_cxx: return blake3::compress_in_place_sse41_cxx;
		case isa::avx2_asm: return nullptr;
		case isa::avx2_cxx: return nullptr;
		case isa::avx512_asm: return blake3::compress_in_place_avx512_asm;
		case isa::avx512_cxx: return blake3::compress_in_place_avx512_cxx;
	}
}

constexpr auto compress_xof_kernel(
	isa const kind
) -> compress_xof_function * {
	switch (kind) {
		case isa::portable: return blake3::compress_xof_portable;
		case isa::sse2_asm: return blake3::compress_xof_sse2_asm;
		case isa::sse2_cxx: return blake3::compress_xof_sse2_cxx;
		case isa::sse41_asm: return blake3::compress_xof_sse41_asm;
		case isa::sse41_cxx: return blake3::compress_xof_sse41_cxx;
		case isa::avx2_asm: return nullptr;
		case isa::avx2_cxx: return nullptr;
		case isa::avx512_asm: return blake3::compress_xof_avx512_asm;
		case isa::avx512_cxx: return blake3::compress_xof_avx512_cxx;
	}
}
	

constexpr auto hash_many_kernel(
	isa const kind
) -> hash_many_function * {
	switch (kind) {
		case isa::portable: return blake3::hash_many_portable;
		case isa::sse2_asm: return blake3::hash_many_sse2_asm;
		case isa::sse2_cxx: return blake3::hash_many_sse2_cxx;
		case isa::sse41_asm: return blake3::hash_many_sse41_asm;
		case isa::sse41_cxx: return blake3::hash_many_sse41_cxx;
		case isa::avx2_asm: return blake3::hash_many_avx2_asm;
		case isa::avx2_cxx: return blake3::hash_many_avx2_cxx;
		case isa::avx512_asm: return blake3::hash_many_avx512_asm;
		case isa::avx512_cxx: return blake3::hash_many_avx512_cxx;
	}
}

using input_length_t = bounded::integer<64, 1024 * 1024>;

auto random_bytes(
	containers::array_size_type<std::byte> const length,
	std::uint64_t const seed
) -> containers::dynamic_array<std::byte> {
	auto engine = std::mt19937(seed);
	auto distribution = std::uniform_int_distribution(std::uint8_t(0x00), std::uint8_t(0xFF));
	return containers::dynamic_array(containers::generate_n(length, [&] {
		return std::byte(distribution(engine));
	}));
}

// Random bytes at a page offset that changes on every call to get(), cycling
// through every offset in a page.
struct random_input {
	random_input(input_length_t const length, std::uint64_t const seed):
		m_buffer(random_bytes(length + page_size(), seed)),
		m_length(length),
		m_offsets(containers::integer_range(page_size()))
	{
		auto const legacy = containers::legacy_range(m_offsets);
		std::shuffle(legacy.begin(), legacy.end(), std::mt19937(seed));
	}

	auto get() -> containers::span<std::byte const> {
		auto const offset = m_offsets[m_offset_index];
		if (m_offset_index == m_offsets.size() - 1_bi) {
			m_offset_index = 0_bi;
		} else {
			++m_offset_index;
		}
		return containers::span(
			containers::take(containers::drop(m_buffer, offset), m_length)
		);
	}

private:
	static constexpr auto max_page_size = 256_bi * kib;
	using page_size_t = bounded::integer<1, bounded::normalize<max_page_size>>;
	static auto page_size() -> page_size_t {
		static auto const result = bounded::check_in_range<page_size_t>(
			sysconf(_SC_PAGESIZE)
		);
		return result;
	}

	containers::dynamic_array<std::byte> m_buffer;
	containers::array_size_type<std::byte> m_length;
	using offsets_t = containers::dynamic_array<
		bounded::integer<0, bounded::normalize<max_page_size - 1_bi>>
	>;
	offsets_t m_offsets;
	containers::index_type<offsets_t> m_offset_index = 0_bi;
};

auto set_bytes_per_iteration(
	benchmark::State & state,
	bounded::integer<64, 1024 * 1024 * bounded::normalize<max_simd_degree>> const bytes
) -> void {
	state.SetBytesProcessed(state.iterations() * std::int64_t(bytes));
}

template<typename Function>
auto skipped(benchmark::State & state, isa const kind, Function * const function) -> bool {
	if (function == nullptr) {
		state.SkipWithMessage(std::format("no {} kernel in this build", kind));
		return true;
	}
	if (not supported(kind)) {
		state.SkipWithMessage(std::format("CPU does not support {}", kind));
		return true;
	}
	return false;
}

void bench_single_compression(benchmark::State & state, isa const kind) {
	auto const function = compress_in_place_kernel(kind);
	if (skipped(state, kind, function)) {
		return;
	}
	constexpr auto length = static_cast<std::uint8_t>(blake3::block_length);
	auto cv = containers::array<std::uint32_t, 8_bi>{1, 1, 1, 1, 1, 1, 1, 1};
	auto input = random_input(bounded::constant<blake3::block_length>, 0);
	auto const block = input.get().data();
	for (auto _ : state) {
		function(containers::data(cv), reinterpret_cast<std::uint8_t const *>(block), length, 0, 0);
		benchmark::DoNotOptimize(cv);
	}
	set_bytes_per_iteration(state, bounded::constant<blake3::block_length>);
}

void bench_single_compression_xof(benchmark::State & state, isa const kind) {
	auto const function = compress_xof_kernel(kind);
	if (skipped(state, kind, function)) {
		return;
	}
	constexpr auto length = static_cast<std::uint8_t>(blake3::block_length);
	auto const cv = containers::array<std::uint32_t, 8_bi>{1, 1, 1, 1, 1, 1, 1, 1};
	auto input = random_input(bounded::constant<blake3::block_length>, 0);
	auto const block = input.get().data();
	auto out = containers::array<std::uint8_t, bounded::constant<blake3::block_length>>();
	for (auto _ : state) {
		function(containers::data(cv), reinterpret_cast<std::uint8_t const *>(block), length, 0, 0, out.data());
		benchmark::DoNotOptimize(out);
	}
	set_bytes_per_iteration(state, bounded::constant<blake3::block_length>);
}
	
auto many_inputs(
	benchmark::State & state,
	isa const kind,
	input_length_t const input_len,
	bool const increment_counter
) -> void {
	auto const function = hash_many_kernel(kind);
	if (skipped(state, kind, function)) {
		return;
	}
	auto const degree = simd_degree(kind);
	auto inputs = containers::make_static_vector(containers::indexed_generate_n(
		degree,
		[&](auto const index) { return random_input(input_len, std::size_t(index)); }
	));
	for (auto _ : state) {
		auto const input_pointers = containers::make_static_vector(
			containers::transform(inputs, [](random_input & input) {
				return reinterpret_cast<std::uint8_t const *>(containers::data(input.get()));
			})
		);
		auto out = containers::array<std::uint8_t, max_simd_degree * bounded::constant<blake3::output_length>>();
		auto const key = containers::array<std::uint32_t, 8_bi>({});
		function(
			containers::data(input_pointers),
			std::size_t(degree),
			std::size_t(input_len / bounded::constant<blake3::block_length>),
			containers::data(key),
			0,
			increment_counter,
			0,
			0,
			0,
			out.data()
		);
		benchmark::DoNotOptimize(out);
	}
	set_bytes_per_iteration(state, degree * input_len);
}

void bench_many_chunks(benchmark::State & state, isa const kind) {
	many_inputs(state, kind, bounded::constant<blake3::chunk_length>, true);
}

void bench_many_parents(benchmark::State & state, isa const kind) {
	many_inputs(state, kind, bounded::constant<blake3::block_length>, false);
}

void bench_incremental(benchmark::State & state, input_length_t const length) {
	auto input = random_input(length, 0);
	for (auto _ : state) {
		auto hasher = blake3::hasher();
		auto const bytes = input.get();
		hasher.update(bytes);
		auto out = hasher.finalize();
		benchmark::DoNotOptimize(out);
	}
	set_bytes_per_iteration(state, length);
}

// Upstream's comment: this should be close to `bench_incremental_0064_kib`,
// within 80% or so.
void bench_two_updates(benchmark::State & state) {
	constexpr auto length = 64_bi * kib;
	auto input = random_input(length, 0);
	for (auto _ : state) {
		auto hasher = blake3::hasher();
		auto const bytes = input.get();
		hasher.update(containers::take(bytes, 1_bi));
		hasher.update(containers::drop(bytes, 1_bi));
		auto out = hasher.finalize();
		benchmark::DoNotOptimize(out);
	}
	set_bytes_per_iteration(state, length);
}

auto register_isa(containers::string_view const name, auto const function) -> void {
	for (auto const value : containers::enum_range<isa>()) {
		benchmark::RegisterBenchmark(
			std::format("{}/{}", name, value),
			function,
			value
		);
	}
}

#define REGISTER_ISA(function) \
	register_isa(containers::string_view(#function), function)

auto const registered = [] {
	REGISTER_ISA(bench_single_compression);
	REGISTER_ISA(bench_single_compression_xof);	REGISTER_ISA(bench_many_chunks);
	REGISTER_ISA(bench_many_parents);

	benchmark::RegisterBenchmark(
		"bench_incremental/1_block",
		bench_incremental,
		bounded::constant<blake3::block_length>
	);

	for (auto const base : containers::integer_range(10_bi)) {
		auto const number_of_kib = (1_bi << base);
		benchmark::RegisterBenchmark(
			std::format("bench_incremental/{}_kib", number_of_kib),
			bench_incremental,
			number_of_kib * kib
		);
	}

	benchmark::RegisterBenchmark(
		"bench_two_updates",
		bench_two_updates
	);

	struct empty {};
	return empty();
}();
