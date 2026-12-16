/*
 * Examining a function pointer whose return type contains a deferred
 * typeof(bitfield) __bitwise in a dead branch must propagate
 * suppressed_type_warn through SYM_FN so a later live sizeof() replays
 * "typeof applied to bitfield type".
 */
#define __bitwise __attribute__((bitwise))

struct S {
	unsigned b : 3;
};

struct S s;
typedef typeof(s.b) __bitwise bw_bf;
typedef bw_bf (*fn_t)(void);

void test(void)
{
	if (0)
		(void)sizeof(fn_t);
	(void)sizeof(fn_t);
}

/*
 * check-name: typeof-bitfield-fn-ret-replay
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-bitfield-fn-ret-replay.c:10:20: warning: typeof applied to bitfield type
 * check-error-end
 */
