#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;
struct fwd_s;

struct outer {
	struct fwd_s *p;
	be32 val;
};

static int probe_then_complete(int x)
{
	int sz = __builtin_constant_p(sizeof(struct outer *));
	return sz ? 1 : (int)sizeof(struct fwd_s *);
}

struct fwd_s {
	int a;
};

static be32 live_use(struct outer *o, int x)
{
	o->val = x;
	return o->val;
}

/*
 * check-name: bitwise-probe-reexam-tag
 * check-command: sparse -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-probe-reexam-tag.c:22:16: warning: incorrect type in assignment (different base types)
bitwise-probe-reexam-tag.c:22:16:    expected restricted be32 [usertype] val
bitwise-probe-reexam-tag.c:22:16:    got int x
 * check-error-end
 */
