cmake_minimum_required(VERSION 3.28 FATAL_ERROR)

project(blake3 LANGUAGES CXX ASM)

enable_testing()

get_directory_property(has_parent PARENT_DIRECTORY)
if (NOT has_parent)
	set(CMAKE_CXX_STANDARD 26)
	set(CMAKE_CXX_STANDARD_REQUIRED On)
	set(CMAKE_CXX_EXTENSIONS Off)

	add_subdirectory(dependencies/bounded-integer)
	add_subdirectory(dependencies/cmake_strict_defaults)
	add_subdirectory(dependencies/doctest)
	set(NLOHMANN_JSON_BUILD_MODULES ON)
	add_subdirectory(dependencies/json)
	add_subdirectory(dependencies/numeric-traits)
	add_subdirectory(dependencies/operators)
	add_subdirectory(dependencies/std_module)

	set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "Disable testing benchmark.")
	add_subdirectory(dependencies/benchmark EXCLUDE_FROM_ALL)
	get_property(benchmark_include_dirs TARGET benchmark PROPERTY INTERFACE_INCLUDE_DIRECTORIES)
	set_property(TARGET benchmark PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${benchmark_include_dirs}")
	target_compile_options(benchmark PUBLIC
		"-Wno-global-constructors"
		"-Wno-c2y-extensions"
	)
endif()

option(BLAKE3_USE_TBB "Enable oneTBB parallelism" OFF)

add_subdirectory(source)