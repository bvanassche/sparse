/*
 * K&R parameters of narrow integer types (signed/unsigned char, signed/unsigned
 * short, and _Bool) receive promoted 'int' arguments in the calling convention
 * and must convert them to their declared types on function entry (including
 * when inlined).
 */
int f_sc(x)
	signed char x;
{
	return x;
}

int f_uc(x)
	unsigned char x;
{
	return x;
}

int f_sh(x)
	short x;
{
	return x;
}

int f_ush(x)
	unsigned short x;
{
	return x;
}

int f_bool(x)
	_Bool x;
{
	return x;
}

static inline int inl_uc(x)
	unsigned char x;
{
	return x;
}

static inline int inl_bool(x)
	_Bool x;
{
	return x;
}

int call_inl(int v)
{
	return inl_uc(v) + inl_bool(v);
}

/*
 * check-name: kr-narrow-int-trunc
 * check-command: test-linearize -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-contains: trunc\\.8 .* <- (32) %arg1
 * check-output-contains: sext\\.32 .* <- (8)
 * check-output-pattern(2): and\\.32 .* <- %arg1, \\$255
 * check-output-contains: trunc\\.16 .* <- (32) %arg1
 * check-output-contains: sext\\.32 .* <- (16)
 * check-output-contains: and\\.32 .* <- %arg1, \\$0xffff
 * check-output-pattern(2): setne\\.32 .* <- %arg1, \\$0
 * check-output-excludes: ret\\.32[[:space:]]*%arg1
 */
