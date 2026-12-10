/*
 * Replaying the raw arguments of an unevaluated builtin after a tag
 * definition must not report errors that were already reported when the
 * call was first evaluated.
 */
int bcp_dup_error(void)
{
	enum e : unsigned char;
	struct box { char pad; enum e e; };
	auto r = __builtin_constant_p(
		__builtin_choose_expr(({ int y = 1; y; }), sizeof(struct box), 0));
	_Static_assert(sizeof(r) > 0, "r");
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));
	return r;
}

unsigned long bos_dup_error(void)
{
	enum e : unsigned char;
	struct box { char pad; enum e e; };
	auto r = __builtin_object_size(
		__builtin_choose_expr(({ int y = 1; y; }),
				      &((struct box){ 1, (enum e)2 }), (void *)0), 0);
	_Static_assert(sizeof(r) > 0, "r");
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));
	return r;
}

/*
 * check-name: reexam-uneval-replay-error
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
reexam-uneval-replay-error.c:11:40: error: bad constant expression
reexam-uneval-replay-error.c:22:40: error: bad constant expression
 * check-error-end
 */
