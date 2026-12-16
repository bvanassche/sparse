struct S48 {
	signed _BitInt(48) x;
};

int *s48_field_to_ptr(struct S48 s)
{
	return (int *)s.x;
}

int *u48_to_ptr(unsigned _BitInt(48) x)
{
	return (int *)x;
}

/*
 * check-name: llvm-utptr-bitint
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl -Wno-int-to-pointer-cast $file
 *
 * check-output-ignore
 * check-output-contains: trunc i64 .* to i48
 * check-output-contains: sext i48 .* to i64
 * check-output-contains: trunc i64 %ARG1\. to i48
 * check-output-contains: zext i48 .* to i64
 * check-output-contains: inttoptr i64
 */
