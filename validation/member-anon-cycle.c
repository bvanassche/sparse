/*
 * Looking up a member through anonymous struct or union members must not
 * recurse forever when such a member is (indirectly) of the enclosing type.
 */

struct s {
	struct s;
	int x;
};

int get_s(struct s *p)
{
	return p->x;
}

int bad_s(struct s *p)
{
	return p->y;
}

struct s g_s = { .x = 1 };
int off_s = __builtin_offsetof(struct s, x);

struct b;
struct a {
	struct b;
	int a;
};
struct b {
	struct a;
	int b;
};

int get_a(struct a *p)
{
	return p->a + p->b;
}

struct a g_a = { .a = 1, .b = 2 };
int off_a = __builtin_offsetof(struct a, b);

union u {
	union u;
	int x;
};

int get_u(union u *p)
{
	return p->x;
}

/*
 * check-name: member-anon-cycle
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
member-anon-cycle.c:7:17: error: unnamed field has incomplete type 'struct s'
member-anon-cycle.c:18:17: error: no member 'y' in struct s
member-anon-cycle.c:30:17: error: unnamed field has incomplete type 'struct a'
member-anon-cycle.c:43:16: error: unnamed field has incomplete type 'union u'
 * check-error-end
 */
