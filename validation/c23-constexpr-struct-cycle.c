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
c23-constexpr-struct-cycle.c:7:18: error: field 's' has incomplete type 'struct s'
c23-constexpr-struct-cycle.c:18:18: error: field 'a' has incomplete type 'struct a'
c23-constexpr-struct-cycle.c:21:20: error: constexpr variable 'g_a' cannot have volatile, atomic, or restrict type
c23-constexpr-struct-cycle.c:24:17: error: field 'u' has incomplete type 'union u'
c23-constexpr-struct-cycle.c:30:20: error: unnamed field has incomplete type 'struct anon'
 * check-error-end
 */
