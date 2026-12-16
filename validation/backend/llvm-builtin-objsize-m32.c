int eq_tilde(const void *p)
{
	return __builtin_object_size(p, 0) == ~(__SIZE_TYPE__)0;
}

int eq_cast_neg1(const void *p)
{
	return __builtin_object_size(p, 0) == (__SIZE_TYPE__)-1;
}

__SIZE_TYPE__ ret_unknown(const void *p)
{
	return __builtin_object_size(p, 0);
}

/*
 * check-name: llvm-builtin-objsize-m32
 * check-command: sparse-llvm-dis -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret i32 1
 * check-output-contains: ret i32 -1
 * check-output-excludes: ret i32 0
 */
