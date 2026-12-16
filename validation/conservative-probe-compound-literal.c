/*
 * Unexpanded anonymous compound literals inside conservative mode-1 and
 * mode-3 probes must not fold __builtin_safe_p() or __builtin_constant_p()
 * to the opposite of real expansion.
 */
typedef unsigned int __attribute__((bitwise)) be32;

enum E1 : unsigned char;
struct B1 {
	enum E1 e;
};

struct box {
	int pad;
	enum E1 e;
};

struct box *side_call(struct box *p);

void test_mode1_branches(int n, be32 v)
{
	_Static_assert(__builtin_safe_p((int[1]){ n++ }) == 0, "safe_p is 0");
	if (__builtin_safe_p((int[1]){ n++ }))
		(void)(v == 1);
	else
		(void)(v == 2);
	switch (__builtin_safe_p((int[1]){ n++ })) {
	case 0:
		(void)(v == 3);
		break;
	case 1:
		(void)(v == 4);
		break;
	}
}

void test_mode3_vla_probe(int n, int *a)
{
	constexpr int (*p1)[sizeof(struct B1) +
			    (__builtin_safe_p((int[1]){ n++ }) ? n : 4)] = nullptr;
	constexpr int (*p2)[sizeof(struct B1) +
			    (__builtin_constant_p((int[1]){ 1 }) ? 4 : n)] = nullptr;
	(void)_Generic(a,
		int[sizeof(struct B1) +
		    (__builtin_safe_p((int[1]){ n++ }) ? n : 4)]: 1,
		default: 0);
	(void)_Generic(a,
		int[sizeof(struct B1) +
		    (__builtin_constant_p((int[1]){ 1 }) ? 4 : n)]: 1,
		default: 0);
	(void)p1;
	(void)p2;
}

unsigned long test_mode1_bos_freeze(int n)
{
	auto sz = __builtin_object_size(
		__builtin_safe_p((int[1]){ n++ })
			? &((struct box){ .pad = 1, .e = (enum E1)2 })
			: side_call(&((struct box){ .pad = 1, .e = (enum E1)2 })),
		0);
	_Static_assert(sizeof(sz) > 0, "sz");
	return sz;
}

enum E1 : unsigned char { E1_0 = 1 } __attribute__((aligned(16)));
_Static_assert(sizeof(struct box) == 8, "bos side_call must freeze box");

/*
 * check-name: conservative-probe-compound-literal
 * check-command: sparse -std=gnu23 -Wbitwise -Wvla -Wno-decl $file
 *
 * check-error-start
conservative-probe-compound-literal.c:24:24: warning: restricted be32 degrades to integer
conservative-probe-compound-literal.c:26:24: warning: restricted be32 degrades to integer
conservative-probe-compound-literal.c:29:24: warning: restricted be32 degrades to integer
conservative-probe-compound-literal.c:32:24: warning: restricted be32 degrades to integer
 * check-error-end
 */
