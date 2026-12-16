struct S {
	unsigned _BitInt(128) b : 64;
};

int f(struct S *s)
{
	switch (s->b) {
	case ((unsigned _BitInt(128))1 << 64):
		return s->b == 0 ? 11 : 22;
	default:
		return 0;
	}
}

/*
 * check-name: vrp-switch-bitint64-oob
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: \$11
 * check-output-excludes: 0x10000000000000000
 */
