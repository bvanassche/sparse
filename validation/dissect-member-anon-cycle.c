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
	return p->x + p->y;
}

struct s g_s = { .x = 1 };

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

union u {
	union u;
	int x;
};

int get_u(union u *p)
{
	return p->x;
}

/*
 * check-name: dissect-member-anon-cycle
 * check-command: test-dissect -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: 13:17  get_s  *-r-   m s\\.x  *int
 * check-output-contains: 13:24  get_s  *-r-   m s\\.y  *bad type
 * check-output-contains: 16:19  g_s  *-w-   m s\\.x  *int
 * check-output-contains: 30:17  get_a  *-r-   m a\\.a  *int
 * check-output-contains: 30:24  get_a  *-r-   m a\\.b  *int
 * check-output-contains: 40:17  get_u  *-r-   m u\\.x  *int
 *
 * check-error-start
dissect-member-anon-cycle.c:7:17: error: unnamed field has incomplete type 'struct s'
dissect-member-anon-cycle.c:24:17: error: unnamed field has incomplete type 'struct a'
dissect-member-anon-cycle.c:34:16: error: unnamed field has incomplete type 'union u'
 * check-error-end
 */
