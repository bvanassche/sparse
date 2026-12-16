double gd;
static void plain_cb(double x) { (void)x; }
static void proto_bad(typeof(1.0) __attribute__((bitwise)));

static void test(void)
{
	(void)(void (*)(typeof(1.0) __attribute__((bitwise))))0;
	(void)(void (*)(typeof(gd) __attribute__((bitwise))))plain_cb;
	(void)sizeof(void (typeof(1.0) __attribute__((bitwise))));
	(void)(void (*)(typeof(1.0) __attribute__((bitwise)) *))0;
	(void)(void (*)(typeof(1.0) __attribute__((bitwise)) [2]))0;
	(void)sizeof(typeof(1.0) __attribute__((bitwise)) *);
}

/*
 * check-name: typeof-fn-param-bitwise-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
typeof-fn-param-bitwise-error.c:3:59: error: invalid modifier
typeof-fn-param-bitwise-error.c:7:61: error: invalid modifier
typeof-fn-param-bitwise-error.c:8:60: error: invalid modifier
typeof-fn-param-bitwise-error.c:9:64: error: invalid modifier
typeof-fn-param-bitwise-error.c:10:62: error: invalid modifier
typeof-fn-param-bitwise-error.c:11:62: error: invalid modifier
typeof-fn-param-bitwise-error.c:12:59: error: invalid modifier
 * check-error-end
 */
