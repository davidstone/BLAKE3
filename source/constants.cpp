export module blake3.constants;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

namespace blake3 {

export constexpr auto cv_length = 32_bi;
export constexpr auto output_length = cv_length;
export constexpr auto block_length = 2_bi * cv_length;
export constexpr auto chunk_length = 16_bi * block_length;

export using cv_length_t = std::remove_const_t<decltype(cv_length)>;

// Chaining value
export using cv_t = containers::array<
	std::uint32_t,
	cv_length / bounded::size_of<std::uint32_t>
>;
export using cv_bytes_t = containers::array<std::uint8_t, cv_length>;

export using block_t = containers::array<std::uint8_t, block_length>;
export using block_view = containers::span<
	std::uint8_t const,
	std::remove_const_t<decltype(block_length)>
>;

export constexpr auto iv = containers::array{
	0x6A09E667U,
	0xBB67AE85U,
	0x3C6EF372U,
	0xA54FF53AU,
	0x510E527FU,
	0x9B05688CU,
	0x1F83D9ABU,
	0x5BE0CD19U,
};

export using schedule_t = containers::array<bounded::integer<0, 15>, 7_bi, 16_bi>;
export constexpr auto message_schedule = schedule_t{{
	{0_bi, 1_bi, 2_bi, 3_bi, 4_bi, 5_bi, 6_bi, 7_bi, 8_bi, 9_bi, 10_bi, 11_bi, 12_bi, 13_bi, 14_bi, 15_bi},
	{2_bi, 6_bi, 3_bi, 10_bi, 7_bi, 0_bi, 4_bi, 13_bi, 1_bi, 11_bi, 12_bi, 5_bi, 9_bi, 14_bi, 15_bi, 8_bi},
	{3_bi, 4_bi, 10_bi, 12_bi, 13_bi, 2_bi, 7_bi, 14_bi, 6_bi, 5_bi, 9_bi, 0_bi, 11_bi, 15_bi, 8_bi, 1_bi},
	{10_bi, 7_bi, 12_bi, 9_bi, 14_bi, 3_bi, 13_bi, 15_bi, 4_bi, 0_bi, 11_bi, 2_bi, 5_bi, 8_bi, 1_bi, 6_bi},
	{12_bi, 13_bi, 9_bi, 11_bi, 15_bi, 10_bi, 14_bi, 8_bi, 7_bi, 2_bi, 5_bi, 3_bi, 0_bi, 1_bi, 6_bi, 4_bi},
	{9_bi, 14_bi, 11_bi, 5_bi, 8_bi, 12_bi, 15_bi, 1_bi, 13_bi, 3_bi, 0_bi, 10_bi, 2_bi, 6_bi, 4_bi, 7_bi},
	{11_bi, 15_bi, 5_bi, 0_bi, 1_bi, 9_bi, 8_bi, 6_bi, 14_bi, 10_bi, 2_bi, 12_bi, 3_bi, 4_bi, 7_bi, 13_bi},
}};

} // namespace blake3
