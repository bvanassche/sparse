typedef __int128 Arr[4];
typedef typeof(*(Arr *)0) __attribute__((aligned(4))) T4;
typedef typeof(*(Arr *)0) __attribute__((aligned(32))) T32;

_Static_assert(_Alignof(T4) == 4, "T4");
_Static_assert(_Alignof(T32) == 32, "T32");

typedef typeof(T4) T4b;
typedef typeof_unqual(T4) T4u;
typedef typeof(T32) T32b;
_Static_assert(_Alignof(T4b) == 4, "T4b");
_Static_assert(_Alignof(T4u) == 4, "T4u");
_Static_assert(_Alignof(T32b) == 32, "T32b");

T4 m4[2];
T32 m32[2];
_Static_assert(_Alignof(m4[0]) == 4, "m4[0]");
_Static_assert(_Alignof(m32[0]) == 32, "m32[0]");

T4 x;
typeof(x) y;
_Static_assert(_Alignof(x) == 4, "x");
_Static_assert(_Alignof(y) == 4, "y");

/*
 * check-name: typeof-resolved-array-typedef-align
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
