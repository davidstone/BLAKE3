module;

#include <benchmark/benchmark.h>

export module blake3.benchmark;

import blake3;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

constexpr auto max_length = 1024_bi * 1024_bi;
using length_t = bounded::integer<1, bounded::normalize<max_length>>;

auto get_length(benchmark::State const & state) -> length_t {
	return bounded::check_in_range<length_t>(state.range(0));
}

auto set_bytes_per_iteration(
	benchmark::State & state,
	length_t const bytes
) -> void {
	state.SetBytesProcessed(state.iterations() * std::int64_t(bytes));
}

auto random_bytes(
	containers::array_size_type<std::byte> const length
) -> containers::dynamic_array<std::byte> {
	auto engine = std::mt19937();
	auto distribution = std::uniform_int_distribution(std::uint8_t(0x00), std::uint8_t(0xFF));
	return containers::dynamic_array(containers::generate_n(length, [&] {
		return std::byte(distribution(engine));
	}));
}

// Random bytes at an offset that changes on every call to get(), so that the
// results don't depend on how one particular allocation happens to be aligned.
struct random_input {
	explicit random_input(length_t const length):
		m_buffer(random_bytes(length + offset_count)),
		m_length(length),
		m_offsets(containers::integer_range(offset_count))
	{
		auto const legacy = containers::legacy_range(m_offsets);
		std::shuffle(legacy.begin(), legacy.end(), std::mt19937());
	}

	auto get() -> containers::span<std::byte const, length_t> {
		auto const offset = m_offsets[m_offset_index];
		if (m_offset_index == offset_count - 1_bi) {
			m_offset_index = 0_bi;
		} else {
			++m_offset_index;
		}
		return containers::take_exactly(containers::drop(m_buffer, offset), m_length);
	}

private:
	// Covers every position relative to a vector, a cache line, and a 4 KiB
	// page. This doesn't need to match the actual page size.
	static constexpr auto offset_count = 4096_bi;

	containers::dynamic_array<std::byte> m_buffer;
	length_t m_length;
	using offsets_t = containers::dynamic_array<
		bounded::integer<0, bounded::normalize<offset_count - 1_bi>>
	>;
	offsets_t m_offsets;
	containers::index_type<offsets_t> m_offset_index = 0_bi;
};

auto bench_incremental(benchmark::State & state) -> void {
	auto const length = get_length(state);
	auto input = random_input(length);
	for (auto _ : state) {
		auto hasher = blake3::hasher();
		hasher.update(input.get());
		auto out = hasher.finalize();
		benchmark::DoNotOptimize(out);
	}
	set_bytes_per_iteration(state, length);
}

// At the same length, this should be close to `bench_incremental`, within 80%
// or so
auto bench_two_updates(benchmark::State & state) -> void {
	auto const length = get_length(state);
	auto input = random_input(length);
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

// The length is the length of the output. The input is a single block.
auto bench_finalize(benchmark::State & state) -> void {
	auto const length = get_length(state);
	auto hasher = blake3::hasher();
	hasher.update(random_bytes(64_bi));
	auto out = containers::dynamic_array(containers::repeat_n(
		length,
		std::byte(0x00)
	));
	for (auto _ : state) {
		benchmark::DoNotOptimize(hasher);
		hasher.finalize(out);
		benchmark::DoNotOptimize(out);
	}
	set_bytes_per_iteration(state, length);
}

BENCHMARK(bench_incremental)->RangeMultiplier(4)->Range(64, std::int64_t(max_length));
BENCHMARK(bench_two_updates)->Arg(1024);
BENCHMARK(bench_finalize)->Arg(64)->Arg(1024);
