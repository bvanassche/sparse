/*
 * Non-readonly clone_probe_expr() must not detach an unevaluated static
 * constexpr local variable into separate probe symbols, which would break
 * pointer equality (&k == &k) when lowering an inlined function to LLVM IR.
 */
static inline int f_inline_cl(void)
{
	static constexpr int k = 1;
	const int *p = &k;
	auto q = (const int *){ &k };
	enum { E = sizeof(q) };
	return (p == q) + (E - E);
}

int call_inline_cl(void)
{
	return f_inline_cl();
}

/*
 * check-name: llvm-inline-static-constexpr-cl-id
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret i32 1
 * check-output-excludes: ret i32 0
 * check-output-excludes: @k\\.1
 */
