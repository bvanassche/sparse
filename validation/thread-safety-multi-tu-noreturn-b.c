/* Companion TU 2 for thread-safety-multi-tu-noreturn.c */
extern void cross_bar(void);
extern void inc_nr(void);

static void test_tu2_redecl(void)
{
	cross_bar();
	nr_data = 1;
}

static void test_tu2_inc_no_redecl(void)
{
	inc_bar();
	nr_data = 2;
}

static void test_tu2_gen0_nr_preserved(void)
{
	inc_nr();
	nr_data = 3;
}

static void test_tu2_ternary_no_nr(int c)
{
	(c ? inc_bar : inc_bar)();
	nr_data = 4;
}

static void test_tu2_comma_no_nr(void)
{
	(0, inc_bar)();
	nr_data = 5;
}

/*
 * check-name: thread-safety-multi-tu-noreturn-b
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-noreturn.h $file
 *
 * check-error-start
thread-safety-multi-tu-noreturn-b.c:8:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
thread-safety-multi-tu-noreturn-b.c:14:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
thread-safety-multi-tu-noreturn-b.c:26:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
thread-safety-multi-tu-noreturn-b.c:32:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
 * check-error-end
 */
