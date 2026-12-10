static int tu_hook(int x);
static int tu_hook2(int x);
static int tu_hook3(int x);
static int tu_unused(int x);

static int (*const pre_fp)(int) = tu_hook;

struct pre_ops {
	int (*fn)(int);
};
static struct pre_ops pre_tbl[1];
static int pre_call(int x)
{
	return pre_tbl[0].fn(x) + pre_fp(x);
}
static struct pre_ops pre_tbl[1] = { { tu_hook2 } };

static int (*const pre_arr[1])(int) = { tu_hook3 };

struct pre_cyc {
	struct pre_cyc *other;
	int (*fn)(int);
};
static struct pre_cyc cyc_b;
static struct pre_cyc cyc_a = { &cyc_b, tu_hook };
static struct pre_cyc cyc_b = { &cyc_a, tu_hook2 };

static int (*const pre_unused)(int) = tu_unused;
