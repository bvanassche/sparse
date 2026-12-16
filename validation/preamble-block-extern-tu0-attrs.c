enum __attribute__((aligned(16))) G : unsigned char;

int u1_direct(void)
{
	return _Alignof(g_obj);
}

int u1_blk(void)
{
	return use_obj(0);
}

/*
 * check-name: preamble-block-extern-tu0-attrs
 * check-command: test-linearize -std=gnu23 -Wno-decl -include preamble-block-extern-tu0-attrs.inc preamble-block-extern-tu0-attrs-tu0.inc $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret\\.32[[:space:]][[:space:]]*\\$16$
 * check-output-excludes: ret\\.32[[:space:]][[:space:]]*\\$2$
 */
