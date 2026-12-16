typedef _Float128 A4[4] __attribute__((aligned(4)));

struct S {
	char c;
	A4 m[2];
};

_Float128 load_member(struct S *s, int i, int j)
{
	return s->m[i][j];
}

_Float128 load_auto_row(struct S *s, int i, int j)
{
	auto row = s->m[i];
	return row[j];
}

_Float128 load_ptr_array(A4 (*p)[2], int i, int j)
{
	return (*p)[i][j];
}

_Float128 load_ptr_row(A4 (*p)[2], int i, int j)
{
	auto row = (*p)[i];
	return row[j];
}

_Float128 load_param_row(A4 p[2], int i, int j)
{
	auto row = p[i];
	return row[j];
}

typedef A4 B8 __attribute__((aligned(8)));
typedef A4 C2 __attribute__((aligned(2)));

extern B8 g_b[2];
extern C2 g_c[2];

void store_2d_reduced(B8 p, C2 q)
{
	*q = 1.0;
	p[0] = 2.0;
	g_b[0][0] = 3.0;
	g_c[0][0] = 4.0;
}

/*
 * check-name: llvm-typedef-array-2d-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(5): load fp128, ptr %0, align 4$
 * check-output-pattern(2): store fp128 .*, align 2$
 * check-output-pattern(2): store fp128 .*, align 8$
 */
