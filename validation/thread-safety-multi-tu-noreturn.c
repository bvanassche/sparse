/* E5: TU 1 noreturn attributes must not leak into TU 2 */
extern void cross_bar(void) __attribute__((noreturn));
extern void inc_bar(void) __attribute__((noreturn));
extern void inc_nr(void);

static void test_tu1(void)
{
	cross_bar();
	nr_data = 1;
}

static void test_tu1_inc(void)
{
	inc_bar();
	nr_data = 2;
}

static void test_tu1_gen0_nr(void)
{
	inc_nr();
	nr_data = 3;
}

static void test_tu1_indirect_nr(int c)
{
	(c ? inc_bar : inc_bar)();
	nr_data = 4;
}

/*
 * check-name: thread-safety-multi-tu-noreturn
 * check-command: sparse -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-noreturn.h $file ./thread-safety-multi-tu-noreturn-b.c
 *
 * check-error-start
./thread-safety-multi-tu-noreturn-b.c:8:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
./thread-safety-multi-tu-noreturn-b.c:14:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
./thread-safety-multi-tu-noreturn-b.c:26:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
./thread-safety-multi-tu-noreturn-b.c:32:9: warning: writing variable 'nr_data' requires holding mutex 'nr_mu' exclusively
 * check-error-end
 */
