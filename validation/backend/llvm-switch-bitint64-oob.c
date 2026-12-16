struct S {
	unsigned _BitInt(128) b : 64;
};

int f(struct S *s)
{
	switch (s->b) {
	case ((unsigned _BitInt(128))1 << 64):
		return s->b == 0 ? 11 : 22;
	case 0:
		return 33;
	default:
		return 0;
	}
}

/*
 * check-name: llvm-switch-bitint64-oob
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: i64 0, label
 * check-output-excludes: i32 11
 */
