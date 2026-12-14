#if defined(__x86_64__)
	#define BLAKE3_IS_X86
	#if defined(_WIN32) || defined(__CYGWIN__)
		#define BLAKE3_USE_WINDOWS_ASM
		#define BLAKE3_USE_ASM
	#elif defined(__unix__) || defined(__APPLE__)
		#define BLAKE3_USE_UNIX_ASM
		#define BLAKE3_USE_ASM
	#endif
#elif defined(__i386__)
	#define BLAKE3_IS_X86
#endif
