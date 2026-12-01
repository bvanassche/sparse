/* On bare-metal ARM, __CHAR32_TYPE__ is unsigned long (uint32_ctype) */
static const __CHAR32_TYPE__ s32[] = U"abc";
_Static_assert(sizeof(s32) == 4 * sizeof(__CHAR32_TYPE__), "U array size");
_Static_assert(_Generic(U"a"[0], __CHAR32_TYPE__: 1, default: 0), "U char32_t");

/*
 * check-name: utf32-arm-char32
 * check-command: sparse --arch=arm --os=none -std=c11 -Wno-decl $file
 */
