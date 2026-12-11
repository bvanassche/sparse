/*
 * Scalarized union loads/stores across OP_PHISOURCE, OP_SEL, OP_SET_*,
 * OP_RET, and binary FP ops must convert operands to the phi_node /
 * instruction type even when LLVM types differ across aggregate, integer,
 * pointer, and floating-point representations.
 */
extern int cond(void);

union pu {
	void *p;
	long l;
};

long phi_loop_union(void *p, long l)
{
	union pu u;

	u.p = p;
	while (cond()) {
		if (cond())
			u.l = l;
	}
	return u.l;
}

long sel_union(int c, void *p, long l)
{
	union pu u;

	if (c)
		u.p = p;
	else
		u.l = l;
	return u.l;
}

int cmp_union(int c, void *p, long l)
{
	union pu u;

	if (c)
		u.p = p;
	else
		u.l = l;
	return u.l == 0;
}

union uf {
	int i;
	float f;
};

float ret_uf(union uf x)
{
	return x.f;
}

union uf make_uf(float f)
{
	union uf u = { .f = f };

	return u;
}

int sel_uf(int c, int i, float f)
{
	union uf u;

	if (c)
		u.i = i;
	else
		u.f = f;
	return u.i;
}

float add_uf(union uf x, float d)
{
	return x.f + d;
}

/*
 * check-name: llvm-phisrc-union
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i64 @phi_loop_union(
 * check-output-contains: phi %union\\.pu
 * check-output-contains: select i1 .*, %union\\.pu
 * check-output-contains: define float @ret_uf(%union\\.uf
 * check-output-contains: define %union\\.uf @make_uf(float
 * check-output-contains: define i32 @sel_uf(
 * check-output-contains: fadd float
 */
