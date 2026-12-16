struct NormalF128 {
	_Float128 x;
};

typedef struct NormalF128 __attribute__((aligned(4))) F128_a4;
typedef struct NormalF128 arr_fa4[4] __attribute__((aligned(4)));
typedef _Float128 arr_raw_fa4[4] __attribute__((aligned(4)));
typedef int arr_i32_a1[4] __attribute__((aligned(1)));

struct __attribute__((packed)) P_arr {
	char c;
	_Float128 arr[4];
};

struct __attribute__((packed)) P_sarr {
	char c;
	struct NormalF128 arr[4];
};

struct __attribute__((packed)) P2d {
	char c;
	_Float128 m[2][4];
};

struct __attribute__((packed)) P_iarr {
	char c;
	int arr[4];
};

struct NonPackedInnerOffset {
	_Float128 pad;
	char c;
	F128_a4 arr[4];
};

extern struct NormalF128 __attribute__((aligned(4))) g_var_arr[4];
extern int __attribute__((aligned(1))) g_raw_i32_arr[4];

_Float128 load_pa_dyn(struct P_arr *p, int i)
{
	return p->arr[i];
}

void copy_ps_dyn(struct NormalF128 *dst, struct P_sarr *p, int i)
{
	*dst = p->arr[i];
}

_Float128 read_var_arr_i(int i)
{
	return g_var_arr[i].x;
}

_Float128 read_arr_td(arr_fa4 *p)
{
	return (*p)[0].x;
}

_Float128 read_arr_td_dyn(arr_fa4 *p, int i)
{
	return (*p)[i].x;
}

_Float128 read_arr_td_param(arr_fa4 p, int i)
{
	return p[i].x;
}

_Float128 read_typeof_arr_td(typeof(arr_fa4) *p, int i)
{
	return (*p)[i].x;
}

_Float128 read_raw_fa4(arr_raw_fa4 *p, int i)
{
	return (*p)[i];
}

_Float128 read_inner_off(struct NonPackedInnerOffset *p, int i)
{
	return p->arr[i].x;
}

_Float128 read_p2d(struct P2d *p, int i, int j)
{
	return p->m[i][j];
}

int load_pi_dyn(struct P_iarr *p, int i)
{
	return p->arr[i];
}

int read_raw_i32(int i)
{
	return g_raw_i32_arr[i];
}

int read_iarr_td(arr_i32_a1 *p)
{
	return (*p)[0];
}

_Float128 load_normal(struct NormalF128 *p)
{
	return p->x;
}

struct UnalignedHolder {
	int pad;
	arr_fa4 a;
};

extern arr_fa4 g_fa4;

_Float128 read_auto_g_fa4(int i)
{
	auto p = g_fa4;
	return p[i].x;
}

_Float128 read_auto_deref_fa4(arr_fa4 *pa, int i)
{
	__auto_type p = *pa;
	return p[i].x;
}

_Float128 read_auto_holder(struct UnalignedHolder *h, int i)
{
	auto p = h->a;
	return p[i].x;
}

_Float128 read_auto_var_arr(int i)
{
	auto p = g_var_arr;
	return p[i].x;
}

/*
 * check-name: llvm-dyn-array-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): load fp128, ptr %0, align 1$
 * check-output-pattern(1): load %struct\\.NormalF128, ptr %0, align 1$
 * check-output-pattern(1): store %struct\\.NormalF128 %R15\\., ptr %1, align 16$
 * check-output-pattern(11): load fp128, ptr %0, align 4$
 * check-output-pattern(3): load i32, ptr %0, align 1$
 * check-output-pattern(1): load fp128, ptr %0, align 16$
 */
