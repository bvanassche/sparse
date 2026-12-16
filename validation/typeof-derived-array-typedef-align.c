typedef __int128 Arr[4];
typedef typeof(*(Arr *)0) __attribute__((aligned(32))) T32;
enum { sz32 = sizeof(T32) };
typedef T32 __attribute__((packed)) T32p;
typedef T32p T32p2;
typedef T32p2 T32p3;
struct S {
	char c;
	T32p2 b;
};
T32p2 m2[2];

_Static_assert(_Alignof(T32p) == 32, "T32p");
_Static_assert(_Alignof(T32p2) == 32, "T32p2");
_Static_assert(_Alignof(T32p3) == 32, "T32p3");
_Static_assert(__builtin_offsetof(struct S, b) == 32, "off b");
_Static_assert(_Alignof(m2) == 32, "m2");
_Static_assert(_Alignof(m2[0]) == 32, "m2[0]");

typedef typeof(*(Arr *)0) __attribute__((aligned(4))) T4;
typedef T4 __attribute__((aligned(8))) T4_8;
T4_8 m_t4_8[2];

_Static_assert(_Alignof(m_t4_8) == 8, "m_t4_8");
_Static_assert(_Alignof(m_t4_8[0]) == 8, "m_t4_8[0]");

/*
 * check-name: typeof-derived-array-typedef-align
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
