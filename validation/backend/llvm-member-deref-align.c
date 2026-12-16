/*
 * Decayed member arrays on packed or reduced-alignment structs and double
 * dereferences of reduced-alignment arrays must preserve reduced alignment.
 */
struct Inner {
	_Float128 a[2];
};

typedef struct Inner __attribute__((aligned(4))) Inner4;

struct __attribute__((packed)) OuterPacked {
	char c;
	struct Inner in;
};

struct __attribute__((packed)) Outer2D {
	char c;
	_Float128 a[2][4];
};

_Float128 read_inner4(Inner4 *p, int i)
{
	auto q = p->a;
	return q[i];
}

_Float128 read_packed(struct OuterPacked *p, int i)
{
	auto q = p->in.a;
	return q[i];
}

_Float128 read_packed_2d_deref(struct Outer2D *s, int j)
{
	auto row = *(s->a);
	return row[j];
}

/*
 * check-name: llvm-member-deref-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load fp128, ptr .*, align 4
 * check-output-pattern(2): load fp128, ptr .*, align 1
 * check-output-excludes: align 16
 */
