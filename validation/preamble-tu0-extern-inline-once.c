struct sf {
	int a;
} __attribute__((designated_init));

void *p_tu1 = &once_tu0;

int use_tu1(long v)
{
	return once_tu0(v);
}

/*
 * check-name: preamble-tu0-extern-inline-once
 * check-command: test-linearize -std=gnu11 -Wno-decl -include ./preamble-tu0-extern-inline-once.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^once_tu0:
 */
