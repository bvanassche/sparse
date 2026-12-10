/*
 * Unevaluated builtins (__builtin_constant_p, unchosen __builtin_choose_expr,
 * __builtin_safe_p, and foldable __builtin_object_size) must not freeze
 * aggregate layouts across TUs or before post-'}' attributes, while runtime
 * __builtin_choose_expr chosen branches and non-foldable __builtin_object_size
 * (type & 1 or calls) still freeze layouts.
 */
enum e_bcp : unsigned char { EBCP = 1 } __attribute__((aligned(16)));
enum e_bce : unsigned char { EBCE = 1 } __attribute__((aligned(16)));
enum e_bsp : unsigned char { EBSP = 1 } __attribute__((aligned(16)));
enum e_bos : unsigned char { EBOS = 1 } __attribute__((aligned(16)));
enum e_cauto : unsigned char { ECAUTO = 1 } __attribute__((aligned(16)));
enum e_ce : unsigned char { ECE = 1 } __attribute__((aligned(16)));

_Static_assert(_Alignof(struct box_bcp) == 16 && sizeof(struct box_bcp) == 32, "bcp");
_Static_assert(_Alignof(struct box_bce) == 16 && sizeof(struct box_bce) == 32, "bce");
_Static_assert(_Alignof(struct box_bsp) == 16 && sizeof(struct box_bsp) == 32, "bsp");
_Static_assert(_Alignof(struct box_bos) == 16 && sizeof(struct box_bos) == 32, "bos");
_Static_assert(_Alignof(struct box_cauto) == 16 && sizeof(struct box_cauto) == 32, "cauto");
_Static_assert(_Alignof(struct box_ce) == 16 && sizeof(struct box_ce) == 32, "ce");
_Static_assert(g_bcp_ce == 1 && g_bcp_ce2 == 1, "bcp_ce_val");

int read_bcp_cauto(void)
{
	return g_bcp_cauto;
}

/* Post-'}' aligned attribute using unchosen __builtin_choose_expr branch. */
enum e_pa : unsigned char;
struct box_pa { char pad; enum e_pa e; };
enum e_pa : unsigned char { EPA = 1 } __attribute__((aligned(
	__builtin_choose_expr(0, ((struct box_pa){ .pad = 1, .e = (enum e_pa)2 }).pad, 16))));
_Static_assert(_Alignof(struct box_pa) == 16 && sizeof(struct box_pa) == 32, "post_attr_bce");

/* Positive controls: runtime-surviving operands must still freeze layouts. */
void *take_box_ptr(void *);

__SIZE_TYPE__ test_bos_call(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	auto r = __builtin_object_size(take_box_ptr(&((struct box1){ .pad = 1, .e = (enum e1)2 })), 0);
	_Static_assert(sizeof(r) > 0, "r1");
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box1) == 1 && sizeof(struct box1) == 2, "bos_call_frozen");
	return r;
}

__SIZE_TYPE__ test_bos_t1(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	auto r = __builtin_object_size(&((struct box2){ .pad = 1, .e = (enum e2)2 }), 1);
	_Static_assert(sizeof(r) > 0, "r2");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 1 && sizeof(struct box2) == 2, "bos_t1_frozen");
	return r;
}

int test_bce_chosen(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	auto r = __builtin_choose_expr(1, ((struct box3){ .pad = 1, .e = (enum e3)2 }).pad, 0);
	_Static_assert(sizeof(r) > 0, "r3");
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box3) == 1 && sizeof(struct box3) == 2, "bce_chosen_frozen");
	return r;
}

/* Negative control: non-constant choose_expr selector reports once, not twice. */
int test_bce_nonconst(int x)
{
	return __builtin_choose_expr(x, 1, 2);
}

/* Undefined identifiers and 1/0 in __builtin_object_size must not crash. */
__SIZE_TYPE__ test_bos_undef_arg0(void)
{
	return __builtin_object_size(undef_bos_sym, 0);
}

__SIZE_TYPE__ test_bos_undef_cast(void)
{
	return __builtin_object_size((void *)undef_bos_sym2, 0);
}

__SIZE_TYPE__ test_bos_undef_arg1(void)
{
	char buf[10];
	return __builtin_object_size(buf, undef_bos_sym3);
}

__SIZE_TYPE__ test_bos_arg1_div0(void)
{
	char buf[10];
	return __builtin_object_size(buf, 1 / 0);
}

/* Unevaluated and dead __builtin_constant_p / __builtin_safe_p stay quiet. */
struct S_bcp { int a; int b; };

int test_bcp_uneval_quiet(void)
{
	enum e4 : unsigned char;
	struct box4 { char pad; enum e4 e; };
	int r = 0;

	r += (int)sizeof(__builtin_constant_p(((struct S_bcp){ .a = 1 / 0 }).a));
	r += __builtin_choose_expr(0, __builtin_constant_p(((struct S_bcp){ .a = 1 / 0 }).a), 0);
	r += 0 ? __builtin_constant_p(((struct S_bcp){ .a = 1 / 0 }).a) : 0;
	r += (int)sizeof(__builtin_safe_p(((struct S_bcp){ .a = 1 / 0 }).a));
	r += (int)sizeof(__builtin_constant_p(((struct S_bcp){ .a = 1, .a = 2 }).a));
	r += 0 ? __builtin_constant_p(((struct box4){ .pad = 1 / 0 }).e) : 0;
	r += 0 ? __builtin_constant_p(((struct box4){ .pad = 1, .pad = 2 }).e) : 0;
	return r;
}

/* Reexam compound-literal offset in __builtin_object_size folds cleanly. */
__SIZE_TYPE__ test_bos_reexam_offset(void)
{
	enum e5 : unsigned char;
	struct box5 { char pad; enum e5 e; };
	char buf[11];
	auto r = __builtin_object_size(buf + ((struct box5){ .pad = 1 }).e, 0);
	_Static_assert(sizeof(r) > 0, "r5");
	enum e5 : unsigned char { E5 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box5) == 16 && sizeof(struct box5) == 32, "grew5");
	return r;
}

__SIZE_TYPE__ test_bos_reexam_arr_grew(void)
{
	enum e6 : unsigned char;
	struct box6 { char pad; enum e6 e; };
	struct box6 buf[10];
	auto r = __builtin_object_size((char *)buf + ((struct box6){ .pad = 1 }).e, 0);
	_Static_assert(sizeof(r) > 0, "r6");
	enum e6 : unsigned char { E6 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box6) == 16 && sizeof(struct box6) == 32, "grew6");
	return r;
}

/*
 * Nested and scalar reexam compound literals, EXPR_COMMA, and EXPR_CONDITIONAL
 * inside __builtin_constant_p / __builtin_safe_p / __builtin_object_size must
 * fold cleanly while keeping aggregate layouts unfrozen.
 */
struct complete_cl { int x; };

int test_bcp_nested_and_scalar_cl(void)
{
	enum e7 : unsigned char;
	struct box7 { char pad; enum e7 e; };
	auto r1 = __builtin_constant_p(((struct complete_cl){ .x = ((struct box7){ .pad = 1 }).e }).x);
	auto r2 = __builtin_safe_p(((struct complete_cl){ .x = ((struct box7){ .pad = 1 }).e }).x);
	auto r3 = __builtin_constant_p((int){ ((struct box7){ .pad = 1 }).e });
	_Static_assert(sizeof(r1) + sizeof(r2) + sizeof(r3) > 0, "r7");
	enum e7 : unsigned char { E7 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box7) == 16 && sizeof(struct box7) == 32, "grew7");
	return (r1 << 2) | (r2 << 1) | r3;
}

__SIZE_TYPE__ test_bos_nested_cl(void)
{
	enum e8 : unsigned char;
	struct box8 { char pad; enum e8 e; };
	char buf[23];
	auto r = __builtin_object_size(buf + ((struct complete_cl){ .x = ((struct box8){ .pad = 1 }).e }).x, 0);
	_Static_assert(sizeof(r) > 0, "r8");
	enum e8 : unsigned char { E8 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box8) == 16 && sizeof(struct box8) == 32, "grew8");
	return r;
}

__SIZE_TYPE__ test_bos_scalar_cl(void)
{
	enum e9 : unsigned char;
	struct box9 { char pad; enum e9 e; };
	char buf[29];
	auto r = __builtin_object_size(buf + (int){ ((struct box9){ .pad = 1 }).e }, 0);
	_Static_assert(sizeof(r) > 0, "r9");
	enum e9 : unsigned char { E9 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box9) == 16 && sizeof(struct box9) == 32, "grew9");
	return r;
}

__SIZE_TYPE__ test_bos_comma_right(void)
{
	enum e10 : unsigned char;
	struct box10 { char pad; enum e10 e; };
	char buf[31];
	auto r = __builtin_object_size((0, buf + ((struct box10){ .pad = 1 }).e), 0);
	_Static_assert(sizeof(r) > 0, "r10");
	enum e10 : unsigned char { E10 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box10) == 16 && sizeof(struct box10) == 32, "grew10");
	return r;
}

__SIZE_TYPE__ test_bos_comma_left(void)
{
	enum e11 : unsigned char;
	struct box11 { char pad; enum e11 e; };
	char buf[37];
	auto r = __builtin_object_size((((struct box11){ .pad = 1 }).e, buf + 0), 0);
	_Static_assert(sizeof(r) > 0, "r11");
	enum e11 : unsigned char { E11 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box11) == 16 && sizeof(struct box11) == 32, "grew11");
	return r;
}

__SIZE_TYPE__ test_bos_ternary_branch(void)
{
	enum e12 : unsigned char;
	struct box12 { char pad; enum e12 e; };
	char buf[41];
	auto r = __builtin_object_size(1 ? (buf + ((struct box12){ .pad = 1 }).e) : buf, 0);
	_Static_assert(sizeof(r) > 0, "r12");
	enum e12 : unsigned char { E12 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box12) == 16 && sizeof(struct box12) == 32, "grew12");
	return r;
}

__SIZE_TYPE__ test_bos_ternary_cond(void)
{
	enum e13 : unsigned char;
	struct box13 { char pad; enum e13 e; };
	char buf[43];
	auto r = __builtin_object_size(((struct box13){ .pad = 1 }).e ? buf + 1 : buf + 0, 0);
	_Static_assert(sizeof(r) > 0, "r13");
	enum e13 : unsigned char { E13 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box13) == 16 && sizeof(struct box13) == 32, "grew13");
	return r;
}

/* Pointer compound literals, pointer comma/cond/elvis, and live BOS inside _Generic. */
__SIZE_TYPE__ test_bos_cl_ptr(void)
{
	enum e14 : unsigned char;
	struct box14 { char pad; enum e14 e; };
	char buf[47];
	auto r = __builtin_object_size((char *){ buf + ((struct box14){ .pad = 1 }).e }, 0);
	_Static_assert(sizeof(r) > 0, "r14");
	enum e14 : unsigned char { E14 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box14) == 16 && sizeof(struct box14) == 32, "grew14");
	return r;
}

__SIZE_TYPE__ test_bos_comma_ptr_cast(void)
{
	enum e15 : unsigned char;
	struct box15 { char pad; enum e15 e; };
	char buf[53];
	auto r = __builtin_object_size(((char *)(__UINTPTR_TYPE__)((struct box15){ .pad = 1 }).e, buf + 0), 0);
	_Static_assert(sizeof(r) > 0, "r15");
	enum e15 : unsigned char { E15 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box15) == 16 && sizeof(struct box15) == 32, "grew15");
	return r;
}

__SIZE_TYPE__ test_bos_cond_ptr_cast(void)
{
	enum e16 : unsigned char;
	struct box16 { char pad; enum e16 e; };
	char buf[59];
	auto r = __builtin_object_size(((char *)(__UINTPTR_TYPE__)((struct box16){ .pad = 1 }).e) ? buf + 1 : buf + 0, 0);
	_Static_assert(sizeof(r) > 0, "r16");
	enum e16 : unsigned char { E16 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box16) == 16 && sizeof(struct box16) == 32, "grew16");
	return r;
}

__SIZE_TYPE__ test_bos_elvis_ptr_cast(void)
{
	enum e17 : unsigned char;
	struct box17 { char pad; enum e17 e; };
	char buf[61];
	auto r = __builtin_object_size(((char *)(__UINTPTR_TYPE__)((struct box17){ .pad = 1 }).e) ?: (buf + 0), 0);
	_Static_assert(sizeof(r) > 0, "r17");
	enum e17 : unsigned char { E17 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box17) == 16 && sizeof(struct box17) == 32, "grew17");
	return r;
}

__SIZE_TYPE__ test_generic_bos_refreeze(int mode, int m)
{
	enum e18 : unsigned char;
	struct box18 { char pad; enum e18 e; };
	auto r1 = _Generic(1, int: ({
		auto x = __builtin_object_size(&((struct box18){ .pad = 1, .e = (enum e18)2 }), 1);
		x;
	}));
	_Static_assert(sizeof(r1) > 0, "r18");
	enum e18 : unsigned char { E18 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box18) == 1 && sizeof(struct box18) == 2, "gen_bos_t1");

	enum e19 : unsigned char;
	struct box19 { char pad; enum e19 e; };
	auto r2 = _Generic(1, int: ({
		auto x = __builtin_object_size(take_box_ptr(&((struct box19){ .pad = 1, .e = (enum e19)2 })), 0);
		x;
	}));
	_Static_assert(sizeof(r2) > 0, "r19");
	enum e19 : unsigned char { E19 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box19) == 1 && sizeof(struct box19) == 2, "gen_bos_call");

	enum e20 : unsigned char;
	struct box20 { char pad; enum e20 e; };
	auto r3 = _Generic(1, int: ({
		auto x = __builtin_object_size(&((struct box20){ .pad = 1, .e = (enum e20)2 }), mode);
		x;
	}));
	_Static_assert(sizeof(r3) > 0, "r20");
	enum e20 : unsigned char { E20 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box20) == 1 && sizeof(struct box20) == 2, "gen_bos_mode");

	enum e21 : unsigned char;
	struct box21 { char pad; enum e21 e; };
	char buf[16];
	auto r4 = _Generic(1, int: ({
		auto x = __builtin_object_size(buf, ((struct box21){ .pad = 1, .e = (enum e21)m }).e & 0);
		x;
	}));
	_Static_assert(sizeof(r4) > 0, "r21");
	enum e21 : unsigned char { E21 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box21) == 1 && sizeof(struct box21) == 2, "gen_bos_arg1");

	enum e22 : unsigned char;
	struct box22 { char pad; enum e22 e; };
	auto r5 = _Generic(1, int: ({
		auto x = __builtin_object_size(buf, ((struct box22){ .pad = 1, .e = (enum e22)2 }).e & 0);
		x;
	}));
	_Static_assert(sizeof(r5) > 0, "r22");
	enum e22 : unsigned char { E22 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box22) == 1 && sizeof(struct box22) == 2, "gen_bos_arg1_const");

	enum e23 : unsigned char;
	struct box23 { char pad; enum e23 e; };
	auto r6 = _Generic(1, int: ({
		auto x = __builtin_object_size(&((struct box23){ .pad = 1, .e = (enum e23)2 }), 0);
		x;
	}));
	_Static_assert(sizeof(r6) > 0, "r23");
	enum e23 : unsigned char { E23 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box23) == 16 && sizeof(struct box23) == 32, "gen_bos_foldable");

	return r1 + r2 + r3 + r4 + r5 + r6;
}

__SIZE_TYPE__ test_generic_bos_fold_offset(void)
{
	enum e24 : unsigned char;
	struct box24 { char pad; enum e24 e; };
	char buf[67];
	auto r = _Generic(1, int: ({
		auto x = __builtin_object_size(buf + ((struct box24){ .pad = 1 }).e, 0);
		x;
	}));
	_Static_assert(sizeof(r) > 0, "r24");
	enum e24 : unsigned char { E24 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box24) == 16 && sizeof(struct box24) == 32, "grew24");
	return r;
}

/*
 * check-name: reexam-init-freeze-uneval-builtins
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./reexam-init-freeze-uneval-builtins.inc ./reexam-init-freeze-uneval-builtins-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$1$
 * check-output-contains: ret\\.32 *\\$7$
 * check-output-contains: ret\\.[0-9]* *\\$11$
 * check-output-contains: ret\\.[0-9]* *\\$23$
 * check-output-contains: ret\\.[0-9]* *\\$29$
 * check-output-contains: ret\\.[0-9]* *\\$31$
 * check-output-contains: ret\\.[0-9]* *\\$37$
 * check-output-contains: ret\\.[0-9]* *\\$41$
 * check-output-contains: ret\\.[0-9]* *\\$43$
 * check-output-contains: ret\\.[0-9]* *\\$47$
 * check-output-contains: ret\\.[0-9]* *\\$53$
 * check-output-contains: ret\\.[0-9]* *\\$59$
 * check-output-contains: ret\\.[0-9]* *\\$61$
 * check-output-contains: ret\\.[0-9]* *\\$67$
 * check-output-contains: ret\\.[0-9]* *\\$320$
 * check-error-start
reexam-init-freeze-uneval-builtins.c:74:38: error: bad constant expression
reexam-init-freeze-uneval-builtins.c:80:38: error: undefined identifier 'undef_bos_sym'
reexam-init-freeze-uneval-builtins.c:85:46: error: undefined identifier 'undef_bos_sym2'
reexam-init-freeze-uneval-builtins.c:91:43: error: undefined identifier 'undef_bos_sym3'
reexam-init-freeze-uneval-builtins.c:97:45: warning: division by zero
reexam-init-freeze-uneval-builtins.c:97:45: warning: division by zero
 * check-error-end
 */
