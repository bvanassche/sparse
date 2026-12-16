/*
 * Struct A holds a pointer to struct B while struct B holds struct A by value.
 * Building B's type while A's body is still incomplete must defer B's body
 * until A is complete so B embeds %struct.A instead of a byte-array fallback.
 */
struct A;
struct B;

struct A {
	struct B *b;
	long x;
	long y;
};

struct B {
	struct A a;
};

struct A ga;
struct B gb;

struct B *get_b(struct A *p)
{
	return p->b;
}

long get_ax(struct B *p)
{
	return p->a.x;
}

/*
 * check-name: llvm-struct-cycle-ptr-init
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.A = type { \\(%struct\\.B\\*\\|ptr\\), i64, i64 }
 * check-output-contains: %struct\\.B = type { %struct\\.A }
 * check-output-contains: @gb = global %struct\\.B zeroinitializer
 */
