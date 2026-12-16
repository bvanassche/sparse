struct pair {
	int a;
	int b;
};

int unssa_vrp_memops(int c, int x)
{
	struct pair p = { 1, 2 };
	int r;

	if (c) {
		p.a = x;
		r = p.a;
	} else {
		r = p.b;
	}
	return r;
}

/*
 * check-name: unssa-vrp-memops
 * check-command: test-unssa -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^unssa_vrp_memops:
 * check-output-contains: ret\\.32
 * check-output-excludes: phi\\.
 */
