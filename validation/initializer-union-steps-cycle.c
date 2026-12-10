/*
 * Recording the union-switch steps of an initializer entry must not recurse
 * forever into cyclic anonymous struct or union members. The sizeof() in the
 * enum examines struct A and struct C while their anonymous member types are
 * still incomplete so that the cycles are only closed afterwards.
 */

struct B;
struct A {
	struct B;
	int a;
};
enum { E = sizeof(struct A) };
struct B {
	struct A;
	int b;
};
struct A g = { { 0 }, 1 };

union V;
struct C {
	union V;
	int c;
};
enum { F = sizeof(struct C) };
union V {
	struct C;
	int v;
};
struct C i = { { 0 }, 1 };

/*
 * check-name: initializer-union-steps-cycle
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
initializer-union-steps-cycle.c:15:17: error: unnamed field has incomplete type 'struct A'
initializer-union-steps-cycle.c:27:17: error: unnamed field has incomplete type 'struct C'
 * check-error-end
 */
