/*
 * A struct or union that contains itself by value, directly, through an
 * array, through an anonymous member or through other structs or unions,
 * has incomplete type at the point of the member declaration and hence is
 * invalid. Diagnose it once and leave the invalid member out of the
 * layout. Since struct layouts are computed lazily, a cycle through other
 * structs or unions is reported at the member that closes the cycle.
 */
struct S { struct S s; int x; };
struct T { struct T a[2]; int y; };
struct U { struct U; int z; };
union V { union V v; int w; };

struct B;
struct A { struct B b; int a; };
struct B { struct A a; int b; };

union X { struct Y { union X x; int q; } y; };

struct F { int n; struct F f[]; };

struct Ok { struct Ok *next; struct { int i; }; int j[2]; };

_Static_assert(sizeof(struct S) == sizeof(int), "S");
_Static_assert(sizeof(struct S) == sizeof(int), "S again");
_Static_assert(sizeof(struct T) == sizeof(int), "T");
_Static_assert(sizeof(struct U) == sizeof(int), "U");
_Static_assert(sizeof(union V) == sizeof(int), "V");
_Static_assert(sizeof(struct A) == 2 * sizeof(int), "A");
_Static_assert(sizeof(struct B) == sizeof(int), "B");
_Static_assert(sizeof(union X) == sizeof(int), "X");
_Static_assert(sizeof(struct Y) == sizeof(int), "Y");
_Static_assert(sizeof(struct F) == sizeof(int), "F");
_Static_assert(sizeof(struct Ok) >= sizeof(void *) + 3 * sizeof(int), "Ok");

int get(struct S *s)
{
	return s->x;
}

/*
 * check-name: struct-self-contain
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
struct-self-contain.c:9:21: error: field 's' has incomplete type 'struct S'
struct-self-contain.c:10:21: error: array type has incomplete element type 'struct T'
struct-self-contain.c:11:20: error: unnamed field has incomplete type 'struct U'
struct-self-contain.c:12:19: error: field 'v' has incomplete type 'union V'
struct-self-contain.c:16:21: error: field 'a' has incomplete type 'struct A'
struct-self-contain.c:18:30: error: field 'x' has incomplete type 'union X'
struct-self-contain.c:20:28: error: array type has incomplete element type 'struct F'
 * check-error-end
 */
