/*
 * Verify that function attributes on declaration specifiers apply only to the
 * declared function (not to a returned function pointer), while attributes
 * placed immediately after '(' before '*' apply to the returned function
 * pointer type (not to the returning function itself).
 */
#define __noreturn __attribute__((noreturn))
#define __pure __attribute__((pure))

void (__noreturn *ret_nr(void))(void);
void (__noreturn **ret_pp(void))(void);
void ((__noreturn *ret_dp(void)))(void);
void (__noreturn *(*fp_ret_nr)(void))(void);
void (__noreturn (*ret_nr2(void)))(void);
void (__noreturn f_paren)(void);
void ((__noreturn f_dparen))(void);
void (__noreturn f_decl(void));
void ((__noreturn f_ddecl(void)));
void (__noreturn (f_outer_decl(void)));
typedef void (__noreturn td_nr_fn(void));
void take_nr_cb(void (__noreturn cb(void)));
void (*(__pure f_pure(void)))(void);
void (__noreturn *(__pure ret_nr_pure(void)))(void);
void (__noreturn (*fp_paren_nr)(void));
__noreturn void (*ret_plain_outer(void))(void);
void (* __noreturn ret_plain_after_star(void))(void);
void plain_fn(void);

_Static_assert(__builtin_has_attribute(f_paren, noreturn), "f_paren noreturn");
_Static_assert(__builtin_has_attribute(f_dparen, noreturn), "f_dparen noreturn");
_Static_assert(__builtin_has_attribute(f_decl, noreturn), "f_decl noreturn");
_Static_assert(__builtin_has_attribute(f_ddecl, noreturn), "f_ddecl noreturn");
_Static_assert(__builtin_has_attribute(f_outer_decl, noreturn), "f_outer_decl noreturn");
_Static_assert(__builtin_has_attribute(f_pure, pure), "f_pure pure");
_Static_assert(__builtin_has_attribute(ret_nr_pure, pure), "ret_nr_pure pure");
_Static_assert(!__builtin_has_attribute(ret_nr_pure, noreturn), "ret_nr_pure not noreturn");
_Static_assert(!__builtin_has_attribute(ret_nr, noreturn), "ret_nr not noreturn");
_Static_assert(!__builtin_has_attribute(ret_nr2, noreturn), "ret_nr2 not noreturn");
_Static_assert(!__builtin_has_attribute(ret_dp, noreturn), "ret_dp not noreturn");
_Static_assert(__builtin_has_attribute(ret_plain_outer, noreturn), "outer noreturn");
_Static_assert(__builtin_has_attribute(ret_plain_after_star, noreturn), "after-star noreturn");
_Static_assert([typeof(ret_nr())] == [void (__noreturn *)(void)], "ret_nr returns noreturn fnptr");
_Static_assert([typeof(ret_nr2())] == [void (__noreturn *)(void)], "ret_nr2 returns noreturn fnptr");
_Static_assert([typeof(ret_dp())] == [void (__noreturn *)(void)], "ret_dp returns noreturn fnptr");
_Static_assert([typeof(f_pure())] == [void (*)(void)], "f_pure returns plain fnptr");
_Static_assert([typeof(ret_nr_pure())] == [void (__noreturn *)(void)], "ret_nr_pure returns noreturn fnptr");
_Static_assert([typeof(fp_paren_nr)] == [void (__noreturn *)(void)], "fp_paren_nr noreturn fnptr");

void test_ok(void)
{
	void (__noreturn *p1)(void) = ret_nr();
	void (__noreturn **p2)(void) = ret_pp();
	void (__noreturn *p3)(void) = ret_dp();
	void (__noreturn *p4)(void) = fp_ret_nr();
	void (__noreturn *p5)(void) = f_decl;
	void (__noreturn *p6)(void) = ret_nr_pure();
	void (*q1)(void) = ret_plain_outer();
	void (*q2)(void) = ret_plain_after_star();
	void (*q3)(void) = f_pure();

	(void)p1;
	(void)p2;
	(void)p3;
	(void)p4;
	(void)p5;
	(void)p6;
	(void)q1;
	(void)q2;
	(void)q3;
}

void test_bad(void)
{
	void (__noreturn *bad_add_nr)(void) = ret_plain_outer();
	void (__noreturn *bad_add_star)(void) = ret_plain_after_star();
	td_nr_fn *bad_td = plain_fn;

	take_nr_cb(plain_fn);
	(void)bad_add_nr;
	(void)bad_add_star;
	(void)bad_td;
}

/*
 * check-name: function-attribute-ret-fnptr
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
function-attribute-ret-fnptr.c:74:62: warning: incorrect type in initializer (different modifiers)
function-attribute-ret-fnptr.c:74:62:    expected void ( [noreturn] *bad_add_nr )( ... )
function-attribute-ret-fnptr.c:74:62:    got void ( * )( ... )
function-attribute-ret-fnptr.c:75:69: warning: incorrect type in initializer (different modifiers)
function-attribute-ret-fnptr.c:75:69:    expected void ( [noreturn] *bad_add_star )( ... )
function-attribute-ret-fnptr.c:75:69:    got void ( * )( ... )
function-attribute-ret-fnptr.c:76:28: warning: incorrect type in initializer (different modifiers)
function-attribute-ret-fnptr.c:76:28:    expected void ( [noreturn] [usertype] *[noreturn] bad_td )( ... )
function-attribute-ret-fnptr.c:76:28:    got void ( * )( ... )
function-attribute-ret-fnptr.c:78:20: warning: incorrect type in argument 1 (different modifiers)
function-attribute-ret-fnptr.c:78:20:    expected void ( [noreturn] *cb )( ... )
function-attribute-ret-fnptr.c:78:20:    got void ( * )( ... )
 * check-error-end
 */
