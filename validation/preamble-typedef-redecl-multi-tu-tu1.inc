struct S_later;
typedef typeof(((struct S_later *)0)->v) td_b;

enum __attribute__((aligned(16))) E : unsigned char;
struct S_later {
	long v;
};

typedef long td_a;

_Static_assert(sizeof(td_a) == sizeof(long), "TU1 td_a must be long");
_Static_assert(sizeof(td_b) == sizeof(long), "TU1 td_b must be long");
