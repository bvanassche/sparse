#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct s_replay_tag {
	be32 f;
};

typedef typeof(((struct s_replay_tag){ .f = 1 }).f == 2) td_replay_tag_t;

static void dead_probe(void)
{
	if (0)
		(void)sizeof(td_replay_tag_t);
}

static void live_replay(void)
{
	td_replay_tag_t x = 0;

	(void)x;
	(void)((struct s_replay_tag){ .f = 2 });
}

/*
 * check-name: typeof-replay-no-tag-clone
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-replay-no-tag-clone.c:8:45: warning: incorrect type in initializer (different base types)
typeof-replay-no-tag-clone.c:8:45:    expected restricted be32 [usertype] f
typeof-replay-no-tag-clone.c:8:45:    got int
typeof-replay-no-tag-clone.c:8:49: warning: restricted be32 degrades to integer
typeof-replay-no-tag-clone.c:21:44: warning: incorrect type in initializer (different base types)
typeof-replay-no-tag-clone.c:21:44:    expected restricted be32 [usertype] f
typeof-replay-no-tag-clone.c:21:44:    got int
 * check-error-end
 */
