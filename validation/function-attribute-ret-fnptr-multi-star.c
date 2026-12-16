void (* __attribute__((noreturn)) *p1)(void);
void (* __attribute__((noreturn)) *f1(void))(void);
void (* [[gnu::noreturn]] *f2(void))(void);
void (* __attribute__((noreturn)) *(*fp1)(void))(void);
void (* __attribute__((noreturn)) **f3(void))(void);
void (* __attribute__((pure)) * __attribute__((noreturn)) f_both(void))(void);
__attribute__((pure)) void (* __attribute__((noreturn)) *f_outer_pure(void))(void);

static_assert(!__builtin_has_attribute(p1, noreturn), "p1 not noreturn");
static_assert(!__builtin_has_attribute(f1, noreturn), "f1 not noreturn");
static_assert(!__builtin_has_attribute(f2, noreturn), "f2 not noreturn");
static_assert(!__builtin_has_attribute(fp1, noreturn), "fp1 not noreturn");
static_assert(!__builtin_has_attribute(f3, noreturn), "f3 not noreturn");

static_assert(__builtin_has_attribute(*p1, noreturn), "*p1 noreturn");
static_assert(__builtin_has_attribute(*f1(), noreturn), "*f1() noreturn");
static_assert(__builtin_has_attribute(*f2(), noreturn), "*f2() noreturn");
static_assert(__builtin_has_attribute(*fp1(), noreturn), "*fp1() noreturn");
static_assert(__builtin_has_attribute(**f3(), noreturn), "**f3() noreturn");

static_assert(__builtin_has_attribute(f_both, noreturn), "f_both noreturn");
static_assert(!__builtin_has_attribute(f_both, pure), "f_both not pure");
static_assert(__builtin_has_attribute(*f_both(), pure), "*f_both() pure");
static_assert(!__builtin_has_attribute(*f_both(), noreturn), "*f_both() not noreturn");

static_assert(__builtin_has_attribute(f_outer_pure, pure), "f_outer_pure pure");
static_assert(__builtin_has_attribute(*f_outer_pure(), noreturn), "*f_outer_pure() noreturn");

static_assert([typeof(*f1())] == [void (__attribute__((noreturn)) *)(void)], "*f1() type");
static_assert([typeof(*p1)] == [void (__attribute__((noreturn)) *)(void)], "*p1 type");
static_assert([typeof(**f3())] == [void (__attribute__((noreturn)) *)(void)], "**f3() type");
static_assert([typeof(*f_both())] == [void (__attribute__((pure)) *)(void)], "*f_both() type");

void (* __attribute__((noreturn)) (*f_paren(void)))(void);
void (* __attribute__((noreturn)) (*fp_ret(void))(int))(void);
void (* __attribute__((noreturn)) ((*f_dparen(void))))(void);
void (* __attribute__((noreturn)) (* (*f_multi_paren(void))))(void);
void (* __attribute__((pure)) * __attribute__((noreturn)) (*f_both_paren(void)))(void);
__attribute__((pure)) void (* __attribute__((noreturn)) (*f_paren_both(void)))(void);
void (* __attribute__((pure)) (*fp_pure(void))(int))(void);

static_assert(!__builtin_has_attribute(f_paren, noreturn), "f_paren not noreturn");
static_assert(__builtin_has_attribute(*f_paren(), noreturn), "*f_paren() noreturn");
static_assert(!__builtin_has_attribute(fp_ret, noreturn), "fp_ret not noreturn");
static_assert(__builtin_has_attribute(fp_ret()(0), noreturn), "fp_ret()(0) noreturn");
static_assert([typeof(*f_paren())] == [void (__attribute__((noreturn)) *)(void)], "*f_paren() type");
static_assert([typeof(fp_ret()(0))] == [void (__attribute__((noreturn)) *)(void)], "fp_ret()(0) type");
static_assert(!__builtin_has_attribute(f_dparen, noreturn), "f_dparen not noreturn");
static_assert(__builtin_has_attribute(*f_dparen(), noreturn), "*f_dparen() noreturn");
static_assert(!__builtin_has_attribute(f_multi_paren, noreturn), "f_multi_paren not noreturn");
static_assert(__builtin_has_attribute(**f_multi_paren(), noreturn), "**f_multi_paren() noreturn");
static_assert([typeof(**f_multi_paren())] == [void (__attribute__((noreturn)) *)(void)], "**f_multi_paren() type");
static_assert(__builtin_has_attribute(f_both_paren, noreturn), "f_both_paren noreturn");
static_assert(!__builtin_has_attribute(f_both_paren, pure), "f_both_paren not pure");
static_assert(__builtin_has_attribute(**f_both_paren(), pure), "**f_both_paren() pure");
static_assert(!__builtin_has_attribute(**f_both_paren(), noreturn), "**f_both_paren() not noreturn");
static_assert([typeof(**f_both_paren())] == [void (__attribute__((pure)) *)(void)], "**f_both_paren() type");
static_assert(__builtin_has_attribute(f_paren_both, pure), "f_paren_both pure");
static_assert(!__builtin_has_attribute(f_paren_both, noreturn), "f_paren_both not noreturn");
static_assert(__builtin_has_attribute(*f_paren_both(), noreturn), "*f_paren_both() noreturn");
static_assert(!__builtin_has_attribute(*f_paren_both(), pure), "*f_paren_both() not pure");
static_assert(!__builtin_has_attribute(fp_pure, pure), "fp_pure not pure");
static_assert(__builtin_has_attribute(fp_pure()(0), pure), "fp_pure()(0) pure");

/*
 * check-name: function-attribute-ret-fnptr-multi-star
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
