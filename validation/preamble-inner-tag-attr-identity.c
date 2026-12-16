/*
 * Applying designated_init or transparent_union to an inner preamble tag
 * must not split intra-TU type identity of an outer cached TU-dependent
 * preamble struct that merely embeds it, while an outer struct that queries
 * __builtin_has_attribute() on that tag (alone or alongside embedding it)
 * must still evict its cached clone.
 */
struct Outer o1;
enum { SZ_O = sizeof(struct Outer) };
struct OuterU u1;
enum { SZ_U = sizeof(struct OuterU) };

_Static_assert(sizeof(struct OuterAttr) == sizeof(char),
	       "before designated_init: OuterAttr must use char");
_Static_assert(sizeof(struct OuterBoth) == sizeof(struct Plain) + sizeof(int),
	       "before designated_init: OuterBoth must use char");

struct __attribute__((designated_init)) Plain;
union __attribute__((transparent_union)) UPlain;

struct Outer o2;
struct OuterU u2;

_Static_assert(sizeof(struct OuterAttr) == sizeof(long),
	       "after designated_init: OuterAttr must evict and use long");
_Static_assert(sizeof(struct OuterBoth) == sizeof(long) * 2,
	       "after designated_init: OuterBoth must evict and use long");

void f(void)
{
	o2 = o1;
	u2 = u1;
}

/*
 * check-name: preamble-inner-tag-attr-identity
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -include preamble-inner-tag-attr-identity.inc $file
 */
