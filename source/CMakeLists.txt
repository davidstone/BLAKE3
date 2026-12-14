add_subdirectory(asm)

add_library(blake3 STATIC)
target_sources(blake3 PUBLIC FILE_SET CXX_MODULES FILES
	avx2_cxx.cpp
	avx512_cxx.cpp
	blake3.cpp
	constants.cpp
	dispatch.cpp
	get_cpu_features.cpp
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
		std_module
	PRIVATE
		blake3-asm
		containers
		strict_defaults
)

if(BLAKE3_USE_TBB)
	find_package(TBB 2021.11.0 REQUIRED QUIET)
	target_sources(blake3 PRIVATE blake3_tbb.cpp)
	target_compile_definitions(blake3 PUBLIC BLAKE3_USE_TBB)
	target_link_libraries(blake3 PRIVATE TBB::tbb)
endif()

add_executable(blake3-test
	main.cpp
)
target_link_libraries(blake3-test PRIVATE blake3 strict_defaults)

add_test(NAME blake3-testing
	COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/test.py" "$<TARGET_FILE:blake3-test>"
)
