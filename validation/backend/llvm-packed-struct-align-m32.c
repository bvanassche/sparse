struct NormalF128 {
	_Float128 x;
};

typedef struct NormalF128 __attribute__((aligned(4))) F128_a4_alias;

struct __attribute__((packed)) PackedWrap {
	char c;
	struct NormalF128 s;
};

struct __attribute__((packed)) Packed0 {
	struct NormalF128 s;
};

struct __attribute__((packed)) PackedAt16 {
	_Float128 a;
	struct NormalF128 s;
};

struct __attribute__((packed)) PackedInt {
	char c;
	int x;
};

extern F128_a4_alias g_alias;

void copy_wrap(struct PackedWrap *p, struct NormalF128 *dst)
{
	*dst = p->s;
}

void store_wrap(struct PackedWrap *p, struct NormalF128 *src)
{
	p->s = *src;
}

void copy_p0(struct Packed0 *p, struct NormalF128 *dst)
{
	*dst = p->s;
}

void copy_p16(struct PackedAt16 *p, struct NormalF128 *dst)
{
	*dst = p->s;
}

int read_pint(struct PackedInt *p)
{
	return p->x;
}

_Float128 read_alias(F128_a4_alias *p)
{
	return p->x;
}

_Float128 read_galias(void)
{
	return g_alias.x;
}

struct __attribute__((packed)) PackedArr {
	char c;
	_Float128 arr[2];
};

struct __attribute__((packed)) Packed2D {
	char c;
	_Float128 m[2][2];
};

_Float128 read_parr_ptr(struct PackedArr *ps)
{
	_Float128 (*p)[2] = &ps->arr;

	return (*p)[1];
}

_Float128 read_p2d_row(struct Packed2D *p)
{
	return *(*(&p->m[0] + 1));
}

/*
 * check-name: llvm-packed-struct-align-m32
 * check-command: sparse-llvm-dis --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): load %struct\.NormalF128, ptr %0, align 1$
 * check-output-pattern(1): store %struct\.NormalF128 %R5\., ptr %1, align 1$
 * check-output-pattern(1): load i32, ptr %0, align 1$
 * check-output-pattern(1): load fp128, ptr %0, align 4$
 * check-output-pattern(1): load fp128, ptr @g_alias, align 4$
 * check-output-pattern(2): load fp128, ptr %0, align 1$
 */
