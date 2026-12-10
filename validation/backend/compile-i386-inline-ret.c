/*
 * Return statements inside an inlined function body must store into the
 * inlined call's result slot and jump to the inlined compound statement's
 * end label rather than returning from the enclosing caller.
 */
static inline int get_s(void)
{
	static int s = 42;
	return s;
}

static inline int pick_val(int c)
{
	if (c)
		return 10;
	return 20;
}

int sum_inlined(void)
{
	return get_s() + get_s();
}

int sum_branched_inline(int a, int b)
{
	return pick_val(a) + pick_val(b);
}

extern int side_fn(int);

static inline int inl_mut_arg(int x)
{
	x = x + 1;
	return x;
}

static inline int inl_inc_arg(int x)
{
	x++;
	return x;
}

static inline int inl_drop_arg(int x)
{
	(void)x;
	return 42;
}

static inline int inl_clobber_arg(int x)
{
	x = 99;
	return x;
}

int call_inl_mut(void)
{
	return inl_mut_arg(5) + inl_inc_arg(5);
}

int call_inl_drop(void)
{
	return inl_drop_arg(side_fn(7));
}

int call_inl_clobber(int a)
{
	inl_clobber_arg(a);
	return a;
}

static inline unsigned int mut_uarg(unsigned int a)
{
	a = 99;
	return a;
}

int call_inl_cast_alias(int x)
{
	int y = x + 1;

	mut_uarg(y);
	return y;
}

static inline long long inl_widen_ret(int x)
{
	return x;
}

long long call_inl_widen_ret(int x)
{
	return inl_widen_ret(x);
}

/*
 * check-name: compile-i386-inline-ret
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^sum_inlined:
 * check-output-contains: ^sum_branched_inline:
 * check-output-contains: ^call_inl_mut:
 * check-output-contains: ^call_inl_drop:
 * check-output-contains: ^call_inl_clobber:
 * check-output-pattern(2): movl[[:space:]]*\\$99, [48](%esp)
 * check-output-excludes: movl[[:space:]]*\\$99, (%esp)
 * check-output-excludes: movl[[:space:]]*\\$99, 12(%esp)
 * check-output-contains: ^call_inl_cast_alias:
 * check-output-contains: ^call_inl_widen_ret:
 * check-output-contains: cltd
 * check-output-contains: call[[:space:]]*side_fn
 * check-output-pattern(10): # end inline
 * check-output-excludes: mov[bwlq][[:space:]].*, \\$
 * check-output-excludes: inc[bwlq][[:space:]]*\\$
 * check-output-contains: # inline return
 */
