export module blake3.constants;

import bounded;
import containers;
import std_module;

using namespace bounded::literal;

namespace blake3 {

export constexpr auto key_length = 32;
export constexpr auto output_length = 32;
export constexpr auto block_length = 64;
export constexpr auto chunk_length = 1024;

// Chaining value
export using cv_t = containers::array<
	std::uint32_t,
	bounded::constant<key_length> / bounded::constant<sizeof(std::uint32_t)>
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

using schedule_t = containers::array<std::uint8_t, 7_bi, 16_bi>;
export constexpr auto message_schedule = schedule_t{{
	{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
	{2, 6, 3, 10, 7, 0, 4, 13, 1, 11, 12, 5, 9, 14, 15, 8},
	{3, 4, 10, 12, 13, 2, 7, 14, 6, 5, 9, 0, 11, 15, 8, 1},
	{10, 7, 12, 9, 14, 3, 13, 15, 4, 0, 11, 2, 5, 8, 1, 6},
	{12, 13, 9, 11, 15, 10, 14, 8, 7, 2, 5, 3, 0, 1, 6, 4},
	{9, 14, 11, 5, 8, 12, 15, 1, 13, 3, 0, 10, 2, 6, 4, 7},
	{11, 15, 5, 0, 1, 9, 8, 6, 14, 10, 2, 12, 3, 4, 7, 13},
}};

} // namespace blake3
