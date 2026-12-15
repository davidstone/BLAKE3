add_subdirectory(asm)

add_library(blake3 STATIC)
target_sources(blake3 PUBLIC FILE_SET CXX_MODULES FILES
	avx2_cxx.cpp
	avx512_cxx.cpp
	blake3.cpp
	constants.cpp
	dispatch.cpp
	get_cpu_features.cpp
	invoke_maybe_parallel.cpp
	neon.cpp
	portable.cpp
	simd_degree.cpp
	sse2_cxx.cpp
	sse41_cxx.cpp
	util.cpp
	x86_asm.cpp
)

target_link_libraries(blake3
	PUBLIC
		containers
		std_module
	PRIVATE
		blake3-asm
		strict_defaults
)

if(BLAKE3_USE_TBB)
	find_package(TBB 2021.11.0 REQUIRED QUIET)
	target_compile_definitions(blake3 PUBLIC BLAKE3_USE_TBB)
	target_link_libraries(blake3 PRIVATE TBB::tbb)
endif()

add_executable(blake3-test)
target_sources(blake3-test PUBLIC FILE_SET CXX_MODULES FILES
	test.cpp
)
target_compile_definitions(blake3-test PRIVATE
	BLAKE3_TEST_VECTORS_PATH="${PROJECT_SOURCE_DIR}/test/test_vectors.json"
)
target_link_libraries(blake3-test PRIVATE
	blake3
	doctest::doctest_with_main
	nlohmann_json_modules
	strict_defaults
)

add_test(blake3-test blake3-test)

add_executable(blake3-benchmark)
target_sources(blake3-benchmark PUBLIC FILE_SET CXX_MODULES FILES
benchmark.cpp
)
target_link_libraries(blake3-benchmark PRIVATE
	blake3
	benchmark_main
	strict_defaults
)
