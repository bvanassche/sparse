/*
 * Verify that inline_function() resets evaluated on cloned parameter symbols
 * so implied argument conversions (e.g. double -> float on K&R inline
 * definitions and composite-prototype function pointers) still run.
 */
static inline double kr_fwd(double d);
double call_kr_fwd(void)
{
	return kr_fwd(2.5);
}

static inline double kr_fwd(x)
	float x;
{
	return x + 1.0;
}

static inline double kr_trail(x)
	float x;
{
	return x + 2.0;
}
static inline double kr_trail(double d);

double call_kr_trail(void)
{
	return kr_trail(3.0);
}

static inline int nonkr_cb(int (*cb)());
static inline int nonkr_cb(int (*cb)(int))
{
	return cb(1);
}
static inline int nonkr_cb(int (*cb)(int));

int call_nonkr_cb(void *p)
{
	return nonkr_cb(p);
}

static inline double kr_addr(x)
	float x;
{
	return x + 7.0;
}
double (*fp)(double) = kr_addr;

double call_kr_addr(void)
{
	return kr_addr(9.25);
}

/*
 * check-name: inline-kr-float-param
 * check-command: test-linearize -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-contains: setfval\\.64 .*%r[0-9].* <- 3\\.500000e+00
 * check-output-contains: setfval\\.64 .*%r[0-9].* <- 5\\.000000e+00
 * check-output-contains: ptrcast\\.
 * check-output-contains: setfval\\.64 .*%r[0-9].* <- 1\\.625000e+01
 * check-output-contains: fcvtf\\.32 .*%r[0-9].* <- (64) %arg1
 * check-output-excludes: store\\.64 .* -> 0\\[x\\]
 */
