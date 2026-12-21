/*
 * Taking the address of a packed struct member or reduced-alignment variable
 * must preserve reduced container_align on the resulting pointer across
 * auto bindings and conditional expressions.
 */
struct __attribute__((packed)) P0 {
	_Float128 x;
};

struct __attribute__((packed)) P4 {
	int c;
	_Float128 x;
};

extern _Float128 gx __attribute__((aligned(4)));
typedef _Float128 __attribute__((aligned(4))) f128_4;
extern f128_4 gx_redecl;
extern _Float128 gx_redecl;

_Float128 f_p0(struct P0 *s)
{
	auto p = &s->x;
	return *p;
}

_Float128 f_p4_cond(struct P4 *s, int c, _Float128 *norm)
{
	auto p = &s->x;
	return *(c ? p : norm);
}

_Float128 f_gx(void)
{
	auto p = &gx;
	return *p;
}

_Float128 f_gx_cond(int c, _Float128 *norm)
{
	auto p = &gx;
	return *(c ? p : norm);
}

_Float128 f_gx_redecl(void)
{
	auto p = &gx_redecl;
	return *p;
}

/*
 * check-name: llvm-addressof-reduced-align
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): load fp128, ptr .*, align 1$
 * check-output-pattern(3): load fp128, ptr .*, align 4$
 * check-output-excludes: align 16
 */
