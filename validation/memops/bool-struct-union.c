struct B {
	_Bool b;
};

union U {
	struct B s;
	unsigned char c;
};

struct Wrap {
	union U u;
	long pad;
};

static _Bool direct_bool_struct(void)
{
	union U u;

	u.c = 2;
	struct B t = u.s;
	return t.b;
}

static _Bool wrapped_bool_struct(void)
{
	struct Wrap w1;

	w1.u.c = 2;
	struct Wrap w2 = w1;
	struct B t = w2.u.s;
	return t.b;
}

struct Bz {
	_Bool b;
	char z[0];
};

union U1 {
	_Bool b;
};

static _Bool zero_arr_bool_struct(void)
{
	union {
		struct Bz s;
		unsigned char c;
	} u;

	u.c = 2;
	struct Bz t = u.s;
	return t.b;
}

static _Bool single_union_bool(void)
{
	union {
		union U1 in;
		unsigned char c;
	} u;

	u.c = 2;
	union U1 t = u.in;
	return t.b;
}

/*
 * check-name: bool-struct-union
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(4): load\\.8
 * check-output-excludes: store\\.8 *\\$2 -> 0\\[t\\]
 */
