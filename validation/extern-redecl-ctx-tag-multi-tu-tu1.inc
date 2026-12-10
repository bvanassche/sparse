extern __builtin_va_list g_ap;
extern int g_p;
struct pre_s {
	typeof((__builtin_va_start(g_ap, g_p), 0)) x;
};

struct tu1_inner;
struct pre_outer {
	struct tu1_inner x;
};
struct tu1_inner {
	typeof((__builtin_va_start(g_ap, g_p), 0)) y;
};
