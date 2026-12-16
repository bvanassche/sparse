typedef unsigned int __attribute__((bitwise)) be32;

static int dead_then_unread(int c)
{
	static be32 x = 1;

	if (0)
		return (int)x;
	(void)c;
	return 0;
}

static int switch_dead_then_unread(void)
{
	static be32 y = 2;

	switch (0) {
	case 1:
		return (int)y;
	}
	return 0;
}

/*
 * check-name: dead-branch-static-replay
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-branch-static-replay.c:5:25: warning: incorrect type in initializer (different base types)
dead-branch-static-replay.c:5:25:    expected restricted be32 static [usertype] x
dead-branch-static-replay.c:5:25:    got int
dead-branch-static-replay.c:15:25: warning: incorrect type in initializer (different base types)
dead-branch-static-replay.c:15:25:    expected restricted be32 static [usertype] y
dead-branch-static-replay.c:15:25:    got int
 * check-error-end
 */
