struct C {
	int b : 65;
	int x;
};
struct B {
	struct C *q;
};
struct A {
	struct B *p;
};
_Static_assert(sizeof(struct A) > 0, "A");
_Static_assert(sizeof(struct B) > 0, "B");

int probe_multihop(int x)
{
	struct A *a = (void *)0;
	char buf[8];

	return __builtin_object_size((a->p->q->x && x) ? buf : buf + 1, 0);
}
struct C live_c;

struct BadPP {
	int b : 65;
	int x;
};
struct HoldPP {
	struct BadPP **pp;
	struct BadPP (*ap)[2];
	struct BadPP *(*fn)(void);
};
_Static_assert(sizeof(struct HoldPP) > 0, "HoldPP");

int probe_compound(int x)
{
	struct HoldPP *h = (void *)0;
	char buf[8];

	return __builtin_object_size(((*h->pp)->x && x) ? buf : buf + 1, 0);
}
struct BadPP live_pp;

/*
 * check-name: bitwise-probe-multihop-ptr-tag-error
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
bitwise-probe-multihop-ptr-tag-error.c:2:15: error: bitfield 'b' is wider (65) than its type (int)
bitwise-probe-multihop-ptr-tag-error.c:24:15: error: bitfield 'b' is wider (65) than its type (int)
 * check-error-end
 */
