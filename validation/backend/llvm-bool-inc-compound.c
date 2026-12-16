struct S {
	_Bool b : 1;
};

_Bool inc_bool(_Bool *p)
{
	return (*p)++;
}

_Bool pre_dec_bool(_Bool *p)
{
	return --(*p);
}

_Bool inc_bf(struct S *s)
{
	return s->b++;
}

_Bool dec_bf(struct S *s)
{
	return --s->b;
}

_Bool add_bf(struct S *s)
{
	return s->b += 2;
}

_Bool add_bf_var(struct S *s, int k)
{
	return s->b += k;
}

/*
 * check-name: llvm-bool-inc-compound
 * check-command: sparse-llvm-dis --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: store i1 true,
 * check-output-contains: icmp ne i32
 * check-output-excludes: add i1
 * check-output-excludes: trunc i32 .* to i1
 */
