/*
 * evaluate_symbol_expression() must not dereference a NULL probe clone
 * when cloning a constexpr initializer for an unevaluated probe fails
 * because the initializer exceeds the probe clone depth limit.
 */
#define T0 1
#define T1 T0 + T0
#define T2 T1 + T1
#define T3 T2 + T2
#define T4 T3 + T3
#define T5 T4 + T4
#define T6 T5 + T5
#define T7 T6 + T6
#define T8 T7 + T7
#define T9 T8 + T8
#define T10 T9 + T9
#define T11 T10 + T10

int f(void)
{
	return sizeof(({ constexpr int x = T11; enum { N = x }; N; }));
}

/*
 * check-name: reexam-probe-clone-depth
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
reexam-probe-clone-depth.c:21:60: error: initializer of constexpr symbol 'x' too complex to evaluate
reexam-probe-clone-depth.c:21:60: error: bad constant expression type
reexam-probe-clone-depth.c:21:44: error: non-constant initializer for constexpr object
reexam-probe-clone-depth.c:21:16: error: cannot size expression
 * check-error-end
 */
