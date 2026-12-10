/*
 * A block-scope extern declaration referencing a static (or static inline)
 * function defined in an -include preamble must propagate its per-TU LLVM
 * function value across the declaration chain so emit_preamble_static_fns()
 * defines the function body and direct calls in the same translation unit
 * share that single definition.
 */
int f2(void)
{
	extern int get_s(void);

	s = 22;
	return get_s();
}

int f2_both(void)
{
	extern int get_s2(void);

	return get_s2();
}

int g2_direct(void)
{
	return get_s2();
}

int f2i(void)
{
	extern int get_si(void);
	int (*p)(void) = get_si;

	return p();
}

/*
 * check-name: llvm-multi-tu-preamble-block-extern-fn
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-block-extern-fn.inc backend/llvm-multi-tu-preamble-block-extern-fn-tu1.inc $file
 *
 * check-output-ignore
 * check-output-excludes: ^declare
 * check-output-contains: define internal i32 @get_s()
 * check-output-contains: define internal i32 @get_s\\.[0-9][0-9]*()
 * check-output-contains: define internal i32 @get_s2()
 * check-output-contains: define internal i32 @get_s2\\.[0-9][0-9]*()
 * check-output-contains: define internal i32 @get_si()
 * check-output-contains: define internal i32 @get_si\\.[0-9][0-9]*()
 * check-output-pattern(2): define internal i32 @get_s2
 * check-output-pattern(2): call i32 @get_s2\\.[0-9][0-9]*()
 */
