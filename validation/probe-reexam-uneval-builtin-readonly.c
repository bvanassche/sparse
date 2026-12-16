/*
 * reexamine_uneval_builtin_args() must clone expressions read-only so shared
 * unexamined record definitions are not examined under error suppression and
 * silenced on later live uses.
 */
enum e : unsigned char;
struct box {
	int pad;
	enum e e;
};

struct BadBit {
	int b : 65;
};

struct BadFlex {
	int arr[];
	int after;
};

struct SelfCycle {
	struct SelfCycle x;
};

char gbuf[8];

static inline int f_after(void)
{
	auto r = __builtin_constant_p(
		_Generic(__builtin_choose_expr(sizeof(struct box) == 8,
					       (int)0, (long)0),
			 int: 1,
			 default: sizeof(struct BadBit) +
				  sizeof(struct BadFlex) +
				  sizeof(struct SelfCycle)));
	_Static_assert(sizeof(r) > 0, "r");
	auto s = __builtin_object_size(
		_Generic(__builtin_choose_expr(sizeof(struct box) == 8,
					       (int)0, (long)0),
			 int: gbuf,
			 default: gbuf + sizeof(struct BadBit)),
		0);
	_Static_assert(sizeof(s) > 0, "s");
	return r + (int)s;
}

enum e : unsigned char { E0 = 1 } __attribute__((aligned(16)));

static inline int use_bad(void)
{
	return sizeof(struct BadBit) + sizeof(struct BadFlex) +
	       sizeof(struct SelfCycle);
}

int caller(void)
{
	return f_after() + use_bad();
}

/*
 * check-name: probe-reexam-uneval-builtin-readonly
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
probe-reexam-uneval-builtin-readonly.c:13:15: error: bitfield 'b' is wider (65) than its type (int)
probe-reexam-uneval-builtin-readonly.c:17:13: error: flexible array member 'arr' is not last
probe-reexam-uneval-builtin-readonly.c:22:26: error: field 'x' has incomplete type 'struct SelfCycle'
 * check-error-end
 */
