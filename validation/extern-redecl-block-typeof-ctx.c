/*
 * typeof_self_redecl_prev() must return the visible target declaration rather
 * than an intervening context-dependent block-scope extern declaration so
 * examine_node_type() does not examine it in the wrong function context, while
 * still inheriting address spaces from the visible target declaration.
 * Cross-block and file-scope externs referencing late-completed
 * context-dependent tags, C23 constexpr initializers, or nested-function
 * parameters must also stay deferred.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))

extern int x_ret;

static inline int f_ret(int n)
{
	extern typeof(({ if (n) return 1; 0; })) x_ret;

	return x_ret;
}

extern typeof(x_ret) x_ret;

void g_void(void)
{
	(void)&x_ret;
}

void *g_ptr(void)
{
	(void)&x_ret;
	return (void *)0;
}

int call_f_ret(int n)
{
	return f_ret(n);
}

extern int x_va;

static inline int f_va(int n, ...)
{
	__builtin_va_list ap;
	extern typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) x_va;

	return x_va;
}

extern typeof(x_va) x_va;

int call_f_va(int n)
{
	return f_va(n, 1);
}

extern int x_tag;

static inline int f_tag(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	struct S *p = (void *)0;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	extern typeof(p->a) x_tag;

	(void)p;
	return x_tag;
}

extern typeof(x_tag) x_tag;

int call_f_tag(int n)
{
	return f_tag(n, 1);
}

void use_pcpu(int __percpu *p);

extern int __percpu x_pcpu;

static inline int f_pcpu(int n)
{
	extern typeof(({ if (n) return 1; 0; })) __percpu x_pcpu;

	use_pcpu(&x_pcpu);
	return 0;
}

extern typeof(x_pcpu) x_pcpu;

void use_x_pcpu(void)
{
	use_pcpu(&x_pcpu);
}

static inline int f_same_block_pcpu(int n)
{
	extern typeof(({ if (n) return 1; 0; })) __percpu x_sb_pcpu;
	extern typeof(x_sb_pcpu) x_sb_pcpu;

	use_pcpu(&x_sb_pcpu);
	return 0;
}

int call_pcpu(int n)
{
	return f_pcpu(n) + f_same_block_pcpu(n);
}

/* Cross-block and block-to-file-scope externs with late-completed tags. */
static inline int f_blk1(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	struct S *p = (void *)0;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	extern typeof(p->a) cross_blk;
	extern typeof(p->a) cross_ext;
	extern typeof(p->a) cross_def;

	(void)p;
	return cross_blk + cross_ext + cross_def;
}

int f_blk2(void)
{
	extern int cross_blk;

	return cross_blk;
}

extern int cross_ext;
int cross_def;

int call_cross(int n)
{
	return f_blk1(n, 1) + cross_ext + cross_def;
}

extern int x_ce_arr[sizeof(int)];

static inline int f_ce_ret(int n)
{
	constexpr int c = sizeof(({ if (n) return 1; 0; }));
	extern int x_ce_arr[c];

	return x_ce_arr[0];
}

extern typeof(x_ce_arr) x_ce_arr;

void g_void_ce(void)
{
	(void)&x_ce_arr;
}

int call_ce_ret(int n)
{
	return f_ce_ret(n);
}

extern int x_param_ret;

static inline int f_param_outer(int n)
{
	int inner(typeof(({ if (n) return 1; 0; })) p)
	{
		extern typeof(p) x_param_ret;

		return x_param_ret + p;
	}

	return inner(0);
}

extern typeof(x_param_ret) x_param_ret;

void g_void_param(void)
{
	(void)&x_param_ret;
}

int call_param_ret(int n)
{
	return f_param_outer(n);
}

/*
 * check-name: extern-redecl-block-typeof-ctx
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
