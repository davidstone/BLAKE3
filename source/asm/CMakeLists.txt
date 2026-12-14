add_library(blake3-asm STATIC
	avx2_x86-64_windows_gnu.S
	avx2_x86-64_unix.S
	avx512_x86-64_windows_gnu.S
	avx512_x86-64_unix.S
	sse2_x86-64_windows_gnu.S
	sse2_x86-64_unix.S
	sse41_x86-64_windows_gnu.S
	sse41_x86-64_unix.S
)
target_include_directories(blake3-asm PUBLIC include)
