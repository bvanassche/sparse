/*
 * Cover inlining fixes in inline.c:
 * - copy_type(SYM_FN) clones arg->decayed_array when it references local symbols.
 * - copy_expression() clones and remaps union_steps for EXPR_INITIALIZER/POS.
 * - collect_expr_local_symbols() / collect_stmt_local_symbols() visit
 *   EXPR_OFFSETOF, EXPR_GENERIC, EXPR_HAS_ATTRIBUTE, STMT_RANGE, STMT_CASE,
 *   and STMT_CONTEXT inside statement expressions without unreplaced warnings.
 */
static inline int fn_decayed_vla(int n)
{
	int (*fp)(int a[n]) = (void *)0;

	(void)fp;
	return n;
}

static inline int local_union_init(int x)
{
	union U {
		int a;
		struct {
			short lo;
			short hi;
		} b;
	};
	const union U u = { .a = 1, .b.lo = (short)x };

	return u.b.lo;
}

static inline int stmt_expr_locals(int v)
{
	struct Box {
		int arr[4];
	};

	return ({
		int idx = 1;
		int gen = v;
		int ha = v;
		int sw = v;
		int lo = 1;
		int hi = 5;
		int lock = 0;
		__SIZE_TYPE__ off = __builtin_offsetof(struct Box, arr[idx]);
		int g = _Generic(gen, int: gen + 1, default: gen);
		int a = __builtin_has_attribute(ha, aligned);
		int r = 0;

		__range__(sw, lo, hi);
		switch (sw) {
		case sizeof(idx) ... sizeof(idx) + 1:
			r = 7;
			break;
		default:
			r = 9;
			break;
		}
		__context__(lock, 1);
		__context__(lock, -1);
		(int)off + g + a + r;
	});
}

int run_all(int k)
{
	return fn_decayed_vla(k) + local_union_init(11) +
	       local_union_init(22) + stmt_expr_locals(4);
}

/*
 * check-name: inline-local-fixes
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-contains: ^run_all:
 */
