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

struct Sub {
	__int128 m[2];
};

typedef struct Sub SubA4[2] __attribute__((aligned(4)));
typedef _Float128 A2D[2][4] __attribute__((aligned(4)));

struct __attribute__((packed)) Outer2D {
	char c;
	_Float128 a[2][4];
};

extern A2D g2d;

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

__int128 read_sub_deref(SubA4 *p, int i)
{
	auto q = (**p).m;
	return q[i];
}

_Float128 read_a2d_deref(A2D *p, int j)
{
	auto row = **p;
	return row[j];
}

_Float128 read_packed_2d_deref(struct Outer2D *s, int j)
{
	auto row = *(s->a);
	return row[j];
}

_Float128 read_global_2d_deref(int j)
{
	auto row = *g2d;
	return row[j];
}

/*
 * check-name: llvm-member-deref-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): load fp128, ptr .*, align 4
 * check-output-pattern(2): load fp128, ptr .*, align 1
 * check-output-contains: load i128, ptr .*, align 4
 * check-output-excludes: align 16
 */
