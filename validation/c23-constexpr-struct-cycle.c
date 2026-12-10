/*
 * Checking the qualifiers of a constexpr object must not recurse forever
 * on an invalid struct or union type that contains itself.
 */

struct s {
	struct s s;
	int x;
};
constexpr struct s g_s = {};

struct b;
struct a {
	struct b b;
	int a;
};
struct b {
	struct a a;
	volatile int b;
};
constexpr struct a g_a = {};

union u {
	union u u;
	int x;
};
constexpr union u g_u = {};

struct anon {
	struct anon;
	int x;
};
constexpr struct anon g_anon = {};

/*
 * check-name: c23-constexpr-struct-cycle
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-struct-cycle.c:21:20: error: constexpr variable 'g_a' cannot have volatile, atomic, or restrict type
 * check-error-end
 */
