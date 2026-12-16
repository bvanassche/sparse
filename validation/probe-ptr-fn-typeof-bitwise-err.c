/*
 * Readonly probe member filtering must not skip cloning SYM_PTR -> SYM_FN
 * members whose signature contains a deferred typeof __bitwise type, or the
 * probe will examine the shared SYM_FN under suppress_errors and swallow
 * hard errors for later live declarations.
 */
#define __bitwise __attribute__((bitwise))

struct Outer {
	void (*fn)(typeof(1.0) __bitwise);
	int a;
};

char buf[16];

unsigned long probe(struct Outer *p, int x)
{
	return __builtin_object_size((p->a && x) ? buf : buf + 1, 0);
}

static struct Outer live_outer;

/*
 * check-name: probe-ptr-fn-typeof-bitwise-err
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
probe-ptr-fn-typeof-bitwise-err.c:10:41: error: invalid modifier
 * check-error-end
 */
