struct S {
	int x;
};

typedef typeof(typeof((struct S){ 0 })) __attribute__((bitwise)) bw_s;
typedef typeof(typeof(1.0)) __attribute__((bitwise)) bw_d;

static bw_s global_s;
static bw_d global_d;

static int test_s(bw_s x)
{
	int r = 0;
	r += (int)~x;
	r += (int)-x;
	r += (int)+x;
	r += !x;
	r += x + 1;
	r += x < 0;
	r += (int)x;
	return r;
}

static int test_d(bw_d x)
{
	return (int)~x + (int)+x;
}

/*
 * check-name: typeof-deferred-bitwise-error
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-deferred-bitwise-error.c:5:66: error: invalid modifier
typeof-deferred-bitwise-error.c:6:54: error: invalid modifier
typeof-deferred-bitwise-error.c:14:19: error: incompatible type for operation (~):
typeof-deferred-bitwise-error.c:14:19:    struct S [usertype] x
typeof-deferred-bitwise-error.c:15:19: error: incompatible type for operation (-):
typeof-deferred-bitwise-error.c:15:19:    struct S [usertype] x
typeof-deferred-bitwise-error.c:16:19: error: incompatible type for operation (+):
typeof-deferred-bitwise-error.c:16:19:    struct S [usertype] x
typeof-deferred-bitwise-error.c:18:16: error: incompatible types for operation (+):
typeof-deferred-bitwise-error.c:18:16:    struct S [usertype] x
typeof-deferred-bitwise-error.c:18:16:    int
typeof-deferred-bitwise-error.c:19:16: error: incompatible types for operation (<):
typeof-deferred-bitwise-error.c:19:16:    struct S [usertype] x
typeof-deferred-bitwise-error.c:19:16:    int
typeof-deferred-bitwise-error.c:26:21: error: incompatible type for operation (~):
typeof-deferred-bitwise-error.c:26:21:    double [usertype] x
 * check-error-end
 */
