/*
 * clone_probe_expr() must not clone labels, break/continue targets, or return
 * targets declared outside the probed subtree; otherwise inlining a static
 * inline function whose unevaluated builtin saved raw_args emits spurious
 * "unreplaced symbol" warnings.
 */
enum e_lbl : unsigned char;
struct box_lbl { char pad; enum e_lbl e; };

static inline int inline_bcp_outer_targets(int c)
{
	int res = 0;
outer_lbl:
	for (;;) {
		auto r = __builtin_constant_p(({
			if (0)
				goto outer_lbl;
			if (0)
				break;
			if (0)
				return 0;
			(void)&&outer_lbl;
			((struct box_lbl){ .pad = 1 }).e;
		}));
		_Static_assert(sizeof(r) > 0, "r_lbl");
		res = r + c;
		break;
	}
	return res;
}

enum e_lbl : unsigned char { ELBL = 1 } __attribute__((aligned(16)));

int call_inline_bcp_outer_targets(int c)
{
	return inline_bcp_outer_targets(c);
}

/*
 * check-name: reexam-inline-raw-labels
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
