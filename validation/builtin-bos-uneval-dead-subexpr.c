/*
 * Unevaluated subexpressions of the __builtin_object_size() pointer
 * argument (the controlling expression and unselected associations of a
 * generic selection, the unchosen arm of __builtin_choose_expr() and the
 * dead arm of a conditional operator with a constant condition) and
 * __builtin_expect() must not be treated as runtime calls. Hence these must
 * not freeze aggregate layouts. Live calls must still freeze layouts.
 */
void *ptr_fn(void);
void *take_box_ptr(void *);

#define BOX &((struct box){ .pad = 1, .e = (enum e)2 })
#define HEAD enum e : unsigned char; struct box { char pad; enum e e; };
#define TAIL(sz, msg)							\
	_Static_assert(sizeof(r) > 0, "r");				\
	enum e : unsigned char { E = 1 } __attribute__((aligned(16)));	\
	_Static_assert(sizeof(struct box) == sz, msg);			\
	return r;

__SIZE_TYPE__ bce_unchosen(void)
{
	HEAD
	auto r = __builtin_object_size(__builtin_choose_expr(1, BOX, ptr_fn()), 0);
	TAIL(32, "bce_unchosen")
}

__SIZE_TYPE__ generic_control(void)
{
	HEAD
	auto r = __builtin_object_size(
		_Generic(ptr_fn(), void *: BOX, default: (void *)0), 0);
	TAIL(32, "generic_control")
}

__SIZE_TYPE__ generic_unselected(void)
{
	HEAD
	auto r = __builtin_object_size(_Generic(1, int: BOX, default: ptr_fn()), 0);
	TAIL(32, "generic_unselected")
}

__SIZE_TYPE__ expect(void)
{
	HEAD
	auto r = __builtin_object_size(
		&((struct box){ .pad = (char)__builtin_expect(1, 1), .e = (enum e)2 }), 0);
	TAIL(32, "expect")
}

__SIZE_TYPE__ cond_dead(void)
{
	HEAD
	auto r = __builtin_object_size(1 ? (void *)BOX : ptr_fn(), 0);
	TAIL(32, "cond_dead")
}

__SIZE_TYPE__ test_sc_and(void)
{
	HEAD
	auto r = __builtin_object_size(
		&((struct box){ .pad = (char)(0 && (long)ptr_fn()), .e = (enum e)2 }), 0);
	TAIL(32, "test_sc_and")
}

__SIZE_TYPE__ test_sc_and_float(void)
{
	HEAD
	auto r = __builtin_object_size(
		&((struct box){ .pad = (char)(0.0 && (long)ptr_fn()), .e = (enum e)2 }), 0);
	TAIL(32, "test_sc_and_float")
}

__SIZE_TYPE__ test_sc_or(void)
{
	HEAD
	auto r = __builtin_object_size(
		&((struct box){ .pad = (char)(1 || (long)ptr_fn()), .e = (enum e)2 }), 0);
	TAIL(32, "test_sc_or")
}

__SIZE_TYPE__ test_sc_or_float(void)
{
	HEAD
	auto r = __builtin_object_size(
		&((struct box){ .pad = (char)(1.5 || (long)ptr_fn()), .e = (enum e)2 }), 0);
	TAIL(32, "test_sc_or_float")
}

__SIZE_TYPE__ test_float_cond(void)
{
	HEAD
	auto r = __builtin_object_size(
		&((struct box){ .pad = (char)(0.0 ? (long)ptr_fn() : 1), .e = (enum e)2 }), 0);
	TAIL(32, "test_float_cond")
}

__SIZE_TYPE__ test_float_cond_true(void)
{
	HEAD
	auto r = __builtin_object_size(
		&((struct box){ .pad = (char)(1.5 ? 1 : (long)ptr_fn()), .e = (enum e)2 }), 0);
	TAIL(32, "test_float_cond_true")
}

/* Positive controls: live calls still freeze layouts. */
__SIZE_TYPE__ bce_chosen_call(void)
{
	HEAD
	auto r = __builtin_object_size(
		__builtin_choose_expr(0, (void *)0, take_box_ptr(BOX)), 0);
	TAIL(2, "bce_chosen_call")
}

__SIZE_TYPE__ generic_selected_call(void)
{
	HEAD
	auto r = __builtin_object_size(
		_Generic(1, int: take_box_ptr(BOX), default: (void *)0), 0);
	TAIL(2, "generic_selected_call")
}

__SIZE_TYPE__ expect_call(void)
{
	HEAD
	auto r = __builtin_object_size(
		(void *)__builtin_expect((long)take_box_ptr(BOX), 1), 0);
	TAIL(2, "expect_call")
}

__SIZE_TYPE__ cond_live_call(void)
{
	HEAD
	auto r = __builtin_object_size(0 ? (void *)0 : take_box_ptr(BOX), 0);
	TAIL(2, "cond_live_call")
}

__SIZE_TYPE__ cond_nonconst(int x)
{
	HEAD
	auto r = __builtin_object_size(x ? (void *)BOX : ptr_fn(), 0);
	TAIL(2, "cond_nonconst")
}

__SIZE_TYPE__ test_sc_and_live(void)
{
	HEAD
	auto r = __builtin_object_size(
		(1 && (long)take_box_ptr(BOX)) ? (void *)BOX : (void *)0, 0);
	TAIL(2, "test_sc_and_live")
}

__SIZE_TYPE__ test_sc_or_live(void)
{
	HEAD
	auto r = __builtin_object_size(
		(0 || (long)take_box_ptr(BOX)) ? (void *)BOX : (void *)0, 0);
	TAIL(2, "test_sc_or_live")
}

__SIZE_TYPE__ test_float_cond_live(void)
{
	HEAD
	auto r = __builtin_object_size(
		(0.0 ? 1 : (long)take_box_ptr(BOX)) ? (void *)BOX : (void *)0, 0);
	TAIL(2, "test_float_cond_live")
}

/*
 * check-name: builtin-bos-uneval-dead-subexpr
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(11): ret\\.[36][24] *\\$32$
 * check-output-excludes: ret\\.[36][24] *\\$2$
 */
