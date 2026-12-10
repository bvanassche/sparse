/*
 * examine_anonymous_member() must guard against cyclic anonymous
 * struct/union containment without losing qualifier propagation down
 * valid nested or repeated non-cyclic anonymous structs/unions.
 */

struct S {
	struct S;
	int x;
};
int sz_s = sizeof(struct S);

struct T {
	typeof(*(struct T *)0);
	int x;
};
int sz_t = sizeof(struct T);

struct B;
struct A {
	const struct B;
	int a;
};
struct B {
	volatile struct A;
	int b;
};
int sz_a = sizeof(struct A);

union U {
	union U;
	int x;
};
int sz_u = sizeof(union U);

struct Qual {
	const struct {
		struct {
			int x;
		};
	};
};

void set_qual(struct Qual *q)
{
	q->x = 1;
}

struct Shared {
	int v;
};

struct PlainUse {
	struct Shared;
};
int sz_plain = sizeof(struct PlainUse);

struct ConstUse {
	const struct {
		struct Shared;
	};
};

void set_const_use(struct ConstUse *c)
{
	c->v = 1;
}

/*
 * check-name: struct-anon-cycle
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
struct-anon-cycle.c:8:17: error: unnamed field has incomplete type 'struct S'
struct-anon-cycle.c:14:31: error: unnamed field has incomplete type 'struct T'
struct-anon-cycle.c:25:26: error: unnamed field has incomplete type 'struct A'
struct-anon-cycle.c:31:16: error: unnamed field has incomplete type 'union U'
struct-anon-cycle.c:46:10: error: assignment to const expression
struct-anon-cycle.c:66:10: error: assignment to const expression
 * check-error-end
 */
