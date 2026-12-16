/*
 * reexamine_uneval_builtin_args() must not examine shared unexamined structs
 * under warning suppression and silence -Wflexible-array-nested on live uses.
 */
enum e : unsigned char;
struct box {
	int pad;
	enum e e;
};

struct Flex {
	int n;
	long arr[];
};

struct NestFlex {
	struct Flex x;
};

static inline int f_after(void)
{
	auto r = __builtin_constant_p(
		_Generic(__builtin_choose_expr(sizeof(struct box) == 8,
					       (int)0, (long)0),
			 int: 1,
			 default: sizeof(struct NestFlex)));
	_Static_assert(sizeof(r) > 0, "r");
	return r;
}

enum e : unsigned char { E0 = 1 } __attribute__((aligned(16)));

static inline int use_nest(void)
{
	return sizeof(struct NestFlex);
}

int caller(void)
{
	return f_after() + use_nest();
}

/*
 * check-name: probe-reexam-uneval-builtin-nestflex
 * check-command: sparse -std=gnu23 -Wflexible-array-nested -Wno-decl $file
 *
 * check-error-start
probe-reexam-uneval-builtin-nestflex.c:17:21: warning: nested flexible array
 * check-error-end
 */
