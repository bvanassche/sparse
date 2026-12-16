typedef _Float128 __attribute__((aligned(4))) F128_a4;
typedef _Float128 __attribute__((aligned(32))) F128_a32;
typedef _Float128 A4[4] __attribute__((aligned(4)));

struct __attribute__((packed)) P {
	char c;
	_Float128 x;
};

struct N {
	_Float128 x;
};

void foo(void);
void *get_ptr(void);

struct __attribute__((packed)) SP {
	char a;
	_Float128 x;
};

struct SP *get_sp(void);
unsigned __int128 *get_u128(void);

_Float128 load_cond_arr(int c, A4 a, _Float128 *norm)
{
	return *(c ? norm : a);
}

_Float128 load_cond_arr_rev(int c, A4 a, _Float128 *norm)
{
	return *(c ? a : norm);
}

_Float128 load_cond_td(int c, F128_a4 *p4, _Float128 *norm)
{
	return *(c ? norm : p4);
}

_Float128 load_cond_auto(int c, F128_a4 *p4, _Float128 *norm)
{
	auto q = c ? norm : p4;

	return *q;
}

_Float128 load_cond_over_norm(int c, F128_a32 *p32, _Float128 *norm)
{
	return *(c ? p32 : norm);
}

_Float128 load_cond_field(int c, struct P *p, struct N *n)
{
	return *(c ? &n->x : &p->x);
}

_Float128 load_cond_stmt(int c, struct P *p, struct N *n)
{
	return *(c ? (foo(), &n->x) : (foo(), &p->x));
}

_Float128 load_comma_arr(A4 a)
{
	return *(foo(), a);
}

_Float128 load_stmt_arr(A4 a)
{
	return *({ foo(); a; });
}

_Float128 load_cast_packed(struct P *p)
{
	return *(_Float128 *)((char *)p + 1);
}

_Float128 load_scalar_td_add(F128_a4 *p)
{
	return *(p + 1);
}

_Float128 load_void_arith(void *p)
{
	return *(_Float128 *)(p + 1);
}

_Float128 load_call_arith(void)
{
	return *(_Float128 *)((char *)get_ptr() + 1);
}

_Float128 load_call_step(void)
{
	return *((_Float128 *)get_ptr() + 1);
}

_Float128 load_preinc_arith(_Float128 *p)
{
	return *(_Float128 *)((char *)++p + 1);
}

_Float128 load_postinc_arith(_Float128 *p)
{
	return *(_Float128 *)((char *)p++ + 1);
}

_Float128 load_lbl_stmt_arith(_Float128 *p)
{
	return *(_Float128 *)((char *)({ goto L; L: p; }) + 1);
}

_Float128 load_xor_arith(_Float128 *p)
{
	return *(_Float128 *)((char *)((unsigned long)p ^ 0) + 1);
}

_Float128 load_neg_arith(_Float128 *p)
{
	return *(_Float128 *)((char *)(-(long)p) + 1);
}

_Float128 load_call_packed_struct(void)
{
	return *(_Float128 *)get_sp();
}

_Float128 load_call_packed_off(void)
{
	return *(_Float128 *)((char *)get_sp() + 4);
}

_Float128 load_preinc_packed(struct SP *p)
{
	return *(_Float128 *)++p;
}

_Float128 load_postinc_packed(struct SP *p)
{
	return *(_Float128 *)p++;
}

_Float128 load_assign_packed(struct SP *p, struct SP *q)
{
	return *(_Float128 *)(p = q);
}

_Float128 load_call_u128_off(void)
{
	return *(_Float128 *)((char *)get_u128() + 1);
}

_Float128 load_single_stmt_lbl(_Float128 *p)
{
	return *(_Float128 *)({ lbl: (void)&&lbl, (char *)p + 1; });
}

static void check_cond_alignof(int c, F128_a4 *p4, _Float128 *norm)
{
	_Static_assert(_Alignof(*(c ? p4 : norm)) == 16, "p4 : norm");
	_Static_assert(_Alignof(*(c ? norm : p4)) == 16, "norm : p4");
}

/*
 * check-name: llvm-expr-ptr-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(7): load fp128, ptr %[0-9][0-9]*, align 4$
 * check-output-pattern(2): load fp128, ptr %[0-9][0-9]*, align 16$
 * check-output-pattern(17): load fp128, ptr %[0-9][0-9]*, align 1$
 */
