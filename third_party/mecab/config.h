#define HAVE_CTYPE_H 1
#define HAVE_DIRENT_H 1
#define HAVE_FCNTL_H 1
#define HAVE_GETENV 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNSIGNED_LONG_LONG_INT 1
#define STDC_HEADERS 1
#define PACKAGE "mecab"
#define VERSION "0.996"
#define MECAB_DEFAULT_RC "mecabrc"
#if defined(_WIN32)
#define HAVE_WINDOWS_H 1
#define HAVE_IO_H 1
#ifndef _stdcall
#define _stdcall __stdcall
#endif
#else
#define HAVE_UNISTD_H 1
#define HAVE_SYS_MMAN_H 1
#define HAVE_MMAP 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_PTHREAD_H 1
#define HAVE_ICONV 1
#define ICONV_CONST
#define HAVE_GCC_ATOMIC_OPS 1
#define HAVE_DLFCN_H 1
#define HAVE_GETPAGESIZE 1
#define HAVE_SYS_TIMES_H 1
#endif
#define SIZEOF_CHAR 1
#define SIZEOF_SHORT 2
#define SIZEOF_INT 4
#define SIZEOF_LONG_LONG 8
