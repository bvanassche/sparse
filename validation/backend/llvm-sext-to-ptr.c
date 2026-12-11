void *s32_to_vptr(int x)
{
	return (void *)x;
}

void *sb24_to_vptr(signed _BitInt(24) x)
{
	return (void *)x;
}

/*
 * check-name: llvm-sext-to-ptr
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): sext i32 .* to i64
 * check-output-pattern(2): inttoptr i64 .* to ptr
 */
