/*
 * examine_typeof_helper() must not copy base->packed onto the typeof node
 * and must compute typedef alignment using node_typedef_alignment().
 */
struct S {
	char c;
	int i;
};

static inline struct S h_s(void)
{
	return (struct S){ 1, 2 };
}

static inline int h_i(void)
{
	return 0;
}

typedef typeof(h_s()) __attribute__((packed)) packed_s_t;
typedef typeof(h_i()) __attribute__((aligned(16))) align16_i_t;
typedef typeof(h_i()) __attribute__((packed, aligned(8))) pa8_t;

_Static_assert(_Alignof(typeof(packed_s_t)) == _Alignof(struct S),
	       "typeof packed typedef keeps struct alignment");

struct P {
	char c;
	typeof(align16_i_t) m;
} __attribute__((packed));
_Static_assert(__builtin_offsetof(struct P, m) == 1,
	       "typeof aligned typedef yields to enclosing packed");

_Static_assert(_Alignof(typeof(pa8_t)) == 8,
	       "typeof packed+aligned typedef preserves explicit alignment");

/*
 * check-name: typeof-packed-typedef-align
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
