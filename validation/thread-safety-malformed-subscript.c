struct __attribute__((capability("mutex"))) mutex {
	int dummy;
};

struct box {
	struct mutex mu;
	int val __attribute__((guarded_by(mu)));
};

static struct mutex arr[4];
static struct box barr[4];

void lock(struct mutex *m) __attribute__((acquire_capability(m)));

void bad_undef_write(void)
{
	undef_arr[] = 1;
}

void bad_undef_lock(void)
{
	lock(undef_arr[]);
}

void bad_known_lock(void)
{
	lock(&arr[]);
}

void bad_struct_subscript(void)
{
	barr[].val = 1;
}

/*
 * check-name: thread-safety malformed empty subscript handling
 * check-command: sparse -Wthread-safety -Wno-decl $file
 *
 * check-error-start
thread-safety-malformed-subscript.c:17:9: error: undefined identifier 'undef_arr'
thread-safety-malformed-subscript.c:22:14: error: undefined identifier 'undef_arr'
thread-safety-malformed-subscript.c:22:13: warning: cannot resolve lock expression
thread-safety-malformed-subscript.c:27:13: warning: cannot resolve lock expression
 * check-error-end
 */
