struct __attribute__((aligned(16))) S {
	int x;
};

extern void bad_cb(char *);

struct Box1 {
	outer_fn_t fn;
};

void test_tu1(outer_fn_t plain, const outer_fn_t cfn, outer_fn_t *pfn,
	      outer_fn_t afn[1], struct Box1 b)
{
	plain(bad_cb);
	cfn(bad_cb);
	(*pfn)(bad_cb);
	afn[0](bad_cb);
	b.fn(bad_cb);
}

/*
 * check-name: preamble-typedef-composite-wrappers
 * check-command: sparse -std=gnu11 -Wno-decl -include preamble-typedef-composite-wrappers.inc preamble-typedef-composite-wrappers-tu0.inc $file
 *
 * check-error-start
preamble-typedef-composite-wrappers-tu0.inc:10:15: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers-tu0.inc:10:15:    expected void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:10:15:    got void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:11:13: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers-tu0.inc:11:13:    expected void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:11:13:    got void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:12:16: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers-tu0.inc:12:16:    expected void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:12:16:    got void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:13:16: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers-tu0.inc:13:16:    expected void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:13:16:    got void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:14:14: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers-tu0.inc:14:14:    expected void ( * )( ... )
preamble-typedef-composite-wrappers-tu0.inc:14:14:    got void ( * )( ... )
preamble-typedef-composite-wrappers.c:14:15: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers.c:14:15:    expected void ( * )( ... )
preamble-typedef-composite-wrappers.c:14:15:    got void ( * )( ... )
preamble-typedef-composite-wrappers.c:15:13: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers.c:15:13:    expected void ( * )( ... )
preamble-typedef-composite-wrappers.c:15:13:    got void ( * )( ... )
preamble-typedef-composite-wrappers.c:16:16: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers.c:16:16:    expected void ( * )( ... )
preamble-typedef-composite-wrappers.c:16:16:    got void ( * )( ... )
preamble-typedef-composite-wrappers.c:17:16: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers.c:17:16:    expected void ( * )( ... )
preamble-typedef-composite-wrappers.c:17:16:    got void ( * )( ... )
preamble-typedef-composite-wrappers.c:18:14: warning: incorrect type in argument 1 (incompatible argument 1 (different type sizes))
preamble-typedef-composite-wrappers.c:18:14:    expected void ( * )( ... )
preamble-typedef-composite-wrappers.c:18:14:    got void ( * )( ... )
 * check-error-end
 */
