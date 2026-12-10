/*
 * Expanding a reference to a constant symbol from an unevaluated context
 * must not expand the initializer of that symbol in place. Otherwise the
 * value of the initializer would be frozen before a tag definition that
 * changes it.
 */
extern char buf[64];

#define DECL								\
	enum e : unsigned char;						\
	struct box { char pad; enum e e; };				\
	const auto sz = __builtin_object_size(				\
		&((struct box){ .pad = 1, .e = (enum e)2 }), 0);
#define TAIL								\
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));	\
	_Static_assert(sizeof(struct box) == 32, "box");		\
	return (int)sz;

int control(void)
{
	DECL
	TAIL
}

int bcp(void)
{
	DECL
	_Static_assert(__builtin_constant_p(sz), "bcp");
	TAIL
}

int bcp_or(void)
{
	DECL
	_Static_assert(__builtin_constant_p(sz) || 1, "bcp_or");
	TAIL
}

int safe_p(void)
{
	DECL
	_Static_assert(__builtin_safe_p(sz), "safe_p");
	TAIL
}

int enum_bcp(void)
{
	DECL
	enum { X = __builtin_constant_p(sz) };
	TAIL
}

int bcp_bos(void)
{
	DECL
	_Static_assert(__builtin_constant_p(__builtin_object_size(buf + sz, 0)) || 1,
		       "bcp_bos");
	TAIL
}

/*
 * check-name: reexam-uneval-const-init
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(6): ret\\.32 *\\$32$
 * check-output-excludes: ret\\.32 *\\$2$
 */
