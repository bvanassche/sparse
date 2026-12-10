/*
 * inline.c:copy_type() must duplicate SYM_RESTRICT wrappers (memoized via
 * type->replace so multiple uses inside one inline body preserve bitwise
 * identity) so TU1 inlining does not permanently mutate a shared preamble
 * SYM_RESTRICT -> SYM_TYPEOF node before TU2 completes a referenced tag.
 * Probe cloning must also clone SYM_RESTRICT -> SYM_TYPEOF wrappers.
 */
struct s_restrict_in { int x; } __attribute__((packed));
enum e_restrict_in : unsigned char { ERIN = 1 } __attribute__((aligned(16)));

int tu2_std(void)
{
	return inl_restrict_std();
}

int tu2_tag(void)
{
	return inl_restrict_tag();
}

int test_probe_restrict(void)
{
	enum e_pr : unsigned char;
	struct box_pr { char pad; enum e_pr e; };
	int r = _Generic(1, int: ({
		auto x = (int)sizeof(typeof(__builtin_choose_expr(
			sizeof(struct box_pr) == 32, 0LL, 0)) __attribute__((bitwise)));
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e_pr : unsigned char { EPR = 1 } __attribute__((aligned(16)));
	return r;
}

/* Probe-cloning SYM_BITFIELD wrapping deferred SYM_TYPEOF */
int test_probe_bitfield(void)
{
	enum e_pbf : unsigned char;
	struct box_pbf { char pad; enum e_pbf e; };
	int r = _Generic(1, int: ({
		auto x = ({
			struct local_bf {
				typeof(__builtin_choose_expr(
					sizeof(struct box_pbf) == 32, 0LL, 0)) b : 24;
			};
			(int)sizeof(struct local_bf);
		});
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e_pbf : unsigned char { EPBF = 1 } __attribute__((aligned(16)));
	return r;
}

/* Named bitwise typedefs wrapping deferred typeof must preserve identity in probes */
typedef __typeof__(1) __attribute__((bitwise)) gbe_probe_t;
struct gbe_holder { gbe_probe_t *p; };
struct gbe_holder g_gbe_h;

int test_named_bw_probe_local(void)
{
	typedef __typeof__(1) __attribute__((bitwise)) loc_be_t;
	loc_be_t *p = (void *)0;
	return sizeof(char[_Generic(p, loc_be_t *: 1, default: 2)]);
}

int test_named_bw_probe_holder(void)
{
	(void)sizeof(struct gbe_holder);
	return sizeof(char[_Generic(g_gbe_h.p, gbe_probe_t *: 1, default: 2)]);
}

int test_named_bw_probe_compat(void)
{
	typedef __typeof__(1) __attribute__((bitwise)) loc_be_t;
	loc_be_t x;
	enum { N = sizeof(char[__builtin_types_compatible_p(__typeof__(x), loc_be_t) + 1]) };
	return N;
}

int test_named_bw_probe_cmp(void)
{
	typedef __typeof__(1) __attribute__((bitwise)) loc_be_t;
	loc_be_t *p = (void *)0;
	return sizeof(char[(p == (loc_be_t *)0) + 1]);
}

/*
 * check-name: inline-copy-restrict-tu
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl -include ./inline-copy-restrict-tu.inc ./inline-copy-restrict-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.32 *\\$1$
 * check-output-pattern(2): ret\\.32 *\\$2$
 * check-output-pattern(2): ret\\.32 *\\$4$
 * check-output-pattern(4): ret\\.32 *\\$8$
 */
