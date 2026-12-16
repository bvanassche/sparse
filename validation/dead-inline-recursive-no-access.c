/*
 * A recursive self-call inside a dead constant if/switch arm of a live
 * static inline call must not mark the callee accessed or emit an
 * out-of-line copy.
 */
typedef unsigned int __attribute__((bitwise)) u32;

static inline int rec_dead_if(const int n)
{
	u32 a = 0;

	if (n) {
		int bad = (int)a;

		return rec_dead_if(n - 1) + bad;
	}
	return 0;
}

static inline int rec_dead_switch(const int n)
{
	u32 a = 0;

	switch (n) {
	case 1: {
		int bad = (int)a;

		return rec_dead_switch(n - 1) + bad;
	}
	default:
		return 0;
	}
}

int test_rec_dead(void)
{
	return rec_dead_if(0) + rec_dead_switch(0);
}

/*
 * check-name: dead-inline-recursive-no-access
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: test_rec_dead:
 * check-output-excludes: rec_dead_if:
 * check-output-excludes: rec_dead_switch:
 */
