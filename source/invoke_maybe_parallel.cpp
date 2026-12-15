module;

#if defined(BLAKE3_USE_TBB)

#include <oneapi/tbb/parallel_invoke.h>

#endif // defined(BLAKE3_USE_TBB)

export module blake3.invoke_maybe_parallel;

namespace blake3 {

export auto invoke_maybe_parallel(
	auto const left,
	auto const right,
	[[maybe_unused]] bool const use_tbb
) noexcept -> void {
#if defined(BLAKE3_USE_TBB)
	if (use_tbb) {
		oneapi::tbb::parallel_invoke(left, right);
		return;
	}
#endif
	left();
	right();
}

} // namespace blake3
