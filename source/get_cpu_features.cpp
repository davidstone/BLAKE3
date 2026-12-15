export module blake3.get_cpu_features;

namespace blake3 {

export struct cpu_features {
	bool sse2;
	bool sse41;
	bool avx2;
	bool avx512;
};

auto get_cpu_features_ref() -> cpu_features & {
	static auto features = cpu_features{
		.sse2 = __builtin_cpu_supports("sse2"),
		.sse41 = __builtin_cpu_supports("sse4.1"),
		.avx2 = __builtin_cpu_supports("avx2"),
		.avx512 =
			__builtin_cpu_supports("avx512f") and
			__builtin_cpu_supports("avx512vl"),
	};
	return features;
}

export auto get_cpu_features() -> cpu_features {
	return get_cpu_features_ref();
}

export auto set_cpu_feature_for_tests(cpu_features const features) -> void {
	get_cpu_features_ref() = features;
}

} // namespace blake3
