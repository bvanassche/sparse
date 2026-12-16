struct Dep;
struct Plain {
	int a;
};
union UPlain {
	int a;
	long b;
};

struct Outer {
	struct Plain p;
	typeof((struct Dep *)0) d;
};

struct OuterU {
	union UPlain u;
	typeof((struct Dep *)0) d;
};

struct OuterAttr {
	typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct Plain, designated_init),
		(long)0, (char)0)) x;
};

struct OuterBoth {
	struct Plain p;
	typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct Plain, designated_init),
		(long)0, (char)0)) x;
};
