/*
 * Probing the value of a constant symbol whose initializer depends on an
 * incomplete tag must not cache that value across the definition of the
 * tag.
 */
extern char buf[64];

#define SZ_DECL								\
	enum e : unsigned char;						\
	struct box { char pad; enum e e; };				\
	enum e3 : unsigned char;					\
	struct box3 { char pad; enum e3 e; };				\
	const auto sz = __builtin_object_size(				\
		&((struct box){ .pad = 1, .e = (enum e)2 }), 0);
#define TAIL(msg)							\
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));	\
	auto r = __builtin_object_size(					\
		&((struct box3){ .pad = 1, .e = (enum e3)2 }),		\
		(sz == 32) ? 0 : 1);					\
	_Static_assert(sizeof(r) > 0, "r");				\
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16))); \
	_Static_assert(sizeof(struct box3) == 32, msg);			\
	return (int)sz + (int)r;

int control_no_probe(void)
{
	SZ_DECL
	TAIL("control_no_probe")
}

int stale_probe(void)
{
	SZ_DECL
	auto r0 = __builtin_object_size(buf, (int)sz - 2);
	_Static_assert(sizeof(r0) > 0, "r0");
	TAIL("stale_probe")
}

/*
 * check-name: reexam-probe-init-stale-gen
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.32 *\\$64$
 * check-output-excludes: ret\\.32 *\\$34$
 */
