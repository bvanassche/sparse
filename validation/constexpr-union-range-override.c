union U {
	int a;
	struct {
		int x;
		int y;
	} s;
};

struct W {
	int pad;
	union U u;
};

static constexpr union U t = { .s = { 1, 2 } };
static constexpr struct W w_sym[2] = {
	[0].u.s = { 10, 20 },
	[1].u.s = { 30, 40 },
	[0 ... 1].u = t,
};

struct WrapArr {
	int pad;
	union U arr[3];
};

static constexpr struct WrapArr wa = {
	.arr[2].s = { 10, 20 },
	.arr[1 ... 2] = t,
};

static constexpr struct W w_braced[2] = {
	[0].u.a = 5,
	[0 ... 1] = { .pad = 9, .u.s = { 1, 2 } },
};

static constexpr struct W w_mix[2] = {
	[0 ... 1] = { .pad = 9, .u.s = { 1, 2 } },
	[1].u.a = 7,
};

int check_ok(void)
{
	return 1 / (w_braced[0].pad == 9 && w_braced[1].pad == 9 &&
		    w_braced[0].u.s.x == 1 && w_braced[0].u.s.y == 2 &&
		    w_braced[1].u.s.x == 1 && w_braced[1].u.s.y == 2 &&
		    w_mix[0].u.s.y == 2 && w_mix[1].u.a == 7);
}

int no_div0_sym(void)
{
	return 1 / w_sym[0].u.s.y + 1 / w_sym[1].u.s.y +
	       1 / wa.arr[2].s.y;
}

int no_div0_mix1(void)
{
	return 1 / w_mix[1].u.s.y;
}

int div0_braced_0(void)
{
	return 1 / (w_braced[0].u.s.y - 2);
}

int div0_braced_1(void)
{
	return 1 / (w_braced[1].u.s.y - 2);
}

int div0_mix_0(void)
{
	return 1 / (w_mix[0].u.s.y - 2);
}

/*
 * check-name: constexpr-union-range-override
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-override-init $file
 *
 * check-error-start
constexpr-union-range-override.c:62:18: warning: division by zero
constexpr-union-range-override.c:67:18: warning: division by zero
constexpr-union-range-override.c:72:18: warning: division by zero
 * check-error-end
 */
