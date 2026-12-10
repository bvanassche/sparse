/*
 * Deferred-typeof narrow-integer K&R parameters (_Bool, char, short) must be
 * promoted to int at call sites just like non-typeof K&R parameters so callers
 * do not emit false -Wcast-truncate warnings.
 */
static inline short h(void)
{
	return 0;
}

int f_short(int x);

int call_before(void)
{
	return f_short(100000);
}

int f_short(x)
	typeof(typeof(h())) x;
{
	return x;
}

int call_after(void)
{
	return f_short(100000);
}

int f_bool(int x);

int f_bool(x)
	typeof((_Bool)0) x;
{
	return x;
}

int call_bool(void)
{
	return f_bool(2);
}

/*
 * check-name: kr-typeof-narrow-int
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 */
