struct Flex {
	int n;
	int d[];
};

struct Shared {
	struct Flex arr[2];
};

static int test(int n)
{
	int k = 0;

	if (0)
		k = sizeof(int [n ? 1 : (int)sizeof(struct Shared)]);
	struct Shared live;
	return k + (int)sizeof(live);
}

/*
 * check-name: reexam-dead-branch-struct-flex
 * check-command: sparse -Wno-decl -Wno-vla $file
 *
 * check-error-start
reexam-dead-branch-struct-flex.c:7:24: warning: array of flexible structures
 * check-error-end
 */
