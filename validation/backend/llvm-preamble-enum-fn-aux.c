/*
 * Do not cache provisional i32 LLVM function types on SYM_FN->aux while a
 * referenced enum tag is still incomplete, so completing the enum to 64-bit
 * in a later translation unit emits matching i64 call signatures.
 */
enum E {
	E_BIG = 1LL << 40,
};

long long call_via_fp(fn_e_t f)
{
	return f(E_BIG);
}

long long call_direct(void)
{
	return get_e(E_BIG);
}

/*
 * check-name: llvm-preamble-enum-fn-aux
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-enum-fn-aux.inc $file
 *
 * check-output-ignore
 * check-output-contains: call i64 %ARG1\.\(i64 1099511627776\)
 * check-output-contains: call i64 @get_e\(i64 1099511627776\)
 * check-output-contains: declare i64 @get_e\(i64\)
 * check-output-excludes: declare i32 @get_e
 */
