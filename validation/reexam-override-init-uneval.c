/*
 * Conservative expansion inside __builtin_object_size / __builtin_constant_p
 * must not mutate live expressions or live const initializers in place, so
 * -Woverride-init and -Wcast-truncate diagnostics still fire on live objects
 * and re-examinable compound literals while dead / unevaluated branches stay
 * quiet.
 */
struct ov_s { int a; int b; };
struct ov_outer { int x; struct ov_s in; int y; };
struct tr_s { char c; int a; };

static const struct tr_s g_tr = { .c = (char)0x1200, .a = 1 };

__SIZE_TYPE__ test_live_const_bos_arg1(void *p)
{
	static const struct ov_s live_const = { .a = 1, .a = 0 };
	return __builtin_object_size(p, live_const.a);
}

__SIZE_TYPE__ test_live_constexpr_bos_arg1(void *p)
{
	constexpr struct ov_s local_ce = { .a = 1, .a = 0 };
	return __builtin_object_size(p, local_ce.a);
}

__SIZE_TYPE__ test_live_nested_bos_bcp(void *p)
{
	static const struct ov_outer nested = { .x = 0, .in = { .a = 1, .b = 2 }, .in.b = 3, .y = 4 };
	return __builtin_object_size(p, __builtin_constant_p(nested.x));
}

int test_live_bos_arg1_cast_truncate(void *p)
{
	return (int)__builtin_object_size(p, (char)0x1200);
}

int test_live_global_const_cast_truncate(void *p)
{
	return (int)__builtin_object_size(p, g_tr.c) + g_tr.a;
}

int test_live_local_const_cast_truncate(void *p)
{
	const struct tr_s local_tr = { .c = (char)0x1200, .a = 1 };
	return (int)__builtin_object_size(p, local_tr.c) + local_tr.c;
}

__SIZE_TYPE__ test_live_bos_arg1_override(void *p)
{
	return __builtin_object_size(p, ((struct ov_s){ .a = 1, .a = 0 }).a);
}

int test_live_reexam_bcp_override(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	return __builtin_constant_p(((struct box1){ .pad = 1, .pad = 2 }).pad);
}

int test_dead_bcp_bos_stays_quiet(void *p)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	int r = 0;
	r += (int)sizeof(__builtin_constant_p(((struct ov_s){ .a = 1, .a = 2 }).a));
	r += 0 ? __builtin_constant_p(((struct ov_s){ .a = 1, .a = 2 }).a) : 0;
	r += 0 ? __builtin_constant_p(((struct box2){ .pad = 1, .pad = 2 }).pad) : 0;
	r += (int)(0 ? __builtin_object_size(p, ((struct ov_s){ .a = 1, .a = 0 }).a) : 0);
	r += (int)(0 ? __builtin_object_size(p, (char)0x1200) : 0);
	return r;
}

/*
 * check-name: reexam-override-init-uneval
 * check-command: sparse -std=gnu23 -Woverride-init -Wcast-truncate -Wno-decl $file
 *
 * check-error-start
reexam-override-init-uneval.c:12:46: warning: cast truncates bits from constant value (1200 becomes 0)
reexam-override-init-uneval.c:16:50: warning: Initializer entry defined twice
reexam-override-init-uneval.c:16:58:   also defined here
reexam-override-init-uneval.c:22:45: warning: Initializer entry defined twice
reexam-override-init-uneval.c:22:53:   also defined here
reexam-override-init-uneval.c:28:58: warning: Initializer entry defined twice
reexam-override-init-uneval.c:28:84:   also defined here
reexam-override-init-uneval.c:34:52: warning: cast truncates bits from constant value (1200 becomes 0)
reexam-override-init-uneval.c:44:51: warning: cast truncates bits from constant value (1200 becomes 0)
reexam-override-init-uneval.c:50:58: warning: Initializer entry defined twice
reexam-override-init-uneval.c:50:66:   also defined here
reexam-override-init-uneval.c:57:54: warning: Initializer entry defined twice
reexam-override-init-uneval.c:57:64:   also defined here
 * check-error-end
 */
