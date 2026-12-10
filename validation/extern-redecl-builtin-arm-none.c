/*
 * On bare-metal ARM (--arch=arm --os=none), uint32_t is unsigned long;
 * __builtin_bswap32 must match __UINT32_TYPE__.
 */
_Static_assert(__builtin_types_compatible_p(typeof(__builtin_bswap32(0)),
					    __UINT32_TYPE__), "bswap32");
_Static_assert(__builtin_types_compatible_p(typeof(__builtin_bswap64(0)),
					    __UINT64_TYPE__), "bswap64");

extern __UINT32_TYPE__ __builtin_bswap32(__UINT32_TYPE__);
extern __UINT64_TYPE__ __builtin_bswap64(__UINT64_TYPE__);

/*
 * check-name: extern-redecl-builtin-arm-none
 * check-command: sparse --arch=arm --os=none -std=gnu23 -Wno-decl $file
 */
