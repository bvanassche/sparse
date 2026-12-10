/*
 * Unevaluated sizeof(gv) must not freeze deferred aggregate layouts, and array
 * bounds referencing re-examinable tags (including nested arrays inside VLA
 * dimensions) must not be baked to stale sizes during unevaluated probes.
 */
int test_uneval_gv_no_freeze(void)
{
	enum e0 : unsigned char;
	struct box0 { char pad; enum e0 e; };
	extern struct box0 gv0;
	enum { S = (int)sizeof(gv0) };
	enum e0 : unsigned char { E0 = 1 } __attribute__((aligned(16)));
	_Static_assert(S == 2, "pre gv0");
	_Static_assert(sizeof(gv0) == 32 && _Alignof(struct box0) == 16,
		       "post gv0");
	return S;
}

int test_vla_inner_array_reexam(int n)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	typedef char vla_t[n + (int)sizeof(char[sizeof(struct box1)])];
	enum { A = (int)_Alignof(vla_t) };
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(sizeof(struct box1) == 32, "box1");
	vla_t a;
	return (int)sizeof(a) + A;
}

int test_const_array_bound_reexam(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	typedef char arr_t[sizeof(struct box2)];
	enum { S0 = (int)sizeof(arr_t) };
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(S0 == 2, "pre arr_t");
	_Static_assert(sizeof(arr_t) == 32, "post arr_t");
	return (int)sizeof(arr_t);
}

/*
 * check-name: reexam-probe-array-reexam
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-contains: add\\.32 .*, \\$33$
 * check-output-contains: ret\\.32 *\\$32$
 * check-output-excludes: add\\.32 .*, \\$3$
 */
