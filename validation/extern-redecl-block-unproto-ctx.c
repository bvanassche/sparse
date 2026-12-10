/*
 * Forming a composite prototype for an unprototyped file-scope or block-scope
 * function redeclaration must not follow out-of-scope context-dependent
 * block-scope extern declarations recorded in NS_BLOCK_EXTERN, nor cross a GNU
 * nested function boundary onto an outer function's context-dependent
 * declaration.
 */
int blk_fn_va(int);

static inline int unused_va(int n, ...)
{
	__builtin_va_list ap;
	extern int blk_fn_va(typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) x);

	(void)blk_fn_va;
	return 0;
}

int blk_fn_va();

static int call_blk_fn_va(int x)
{
	return blk_fn_va(x);
}

int blk_fn_ret(int);

static inline int unused_ret(int n)
{
	extern int blk_fn_ret(typeof(({ if (n) return 1; 0; })) x);

	(void)blk_fn_ret;
	return 0;
}

int blk_fn_ret();

static void call_blk_fn_ret(int x)
{
	blk_fn_ret(x);
}

static void call_blk_fn_ret_inner(int x)
{
	extern int blk_fn_ret();

	blk_fn_ret(x);
}

int outer_va(int n, ...)
{
	__builtin_va_list ap;
	extern int nf_va(typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) x);

	void inner(void)
	{
		extern int nf_va();
		int (*fp)() = nf_va;
		(void)fp;
	}
	inner();
	return 0;
}

int outer_ret(int n)
{
	extern int nf_ret(typeof(({ if (n) return 1; 0; })) x);

	void inner(void)
	{
		{
			extern int nf_ret();
			int (*fp)() = nf_ret;
			(void)fp;
		}
	}
	inner();
	return 0;
}

int outer_tag(int n)
{
	struct late_ctx;
	extern int nf_tag(struct late_ctx p);
	struct late_ctx {
		typeof(({ if (n) return 1; 0; })) x;
	};

	void inner(void)
	{
		extern int nf_tag();
		int (*fp)() = nf_tag;
		(void)fp;
	}
	inner();
	return 0;
}

int use_all(int x)
{
	call_blk_fn_ret(x);
	call_blk_fn_ret_inner(x);
	return call_blk_fn_va(x) + outer_va(x, 1) + outer_ret(x) + outer_tag(x);
}

/*
 * check-name: extern-redecl-block-unproto-ctx
 * check-command: sparse -std=gnu11 -Wno-decl $file
 */
