/*
 * K&R parameters with deferred nested typeof must apply default integer
 * promotions for prototype compatibility (without promoting _BitInt), preserve
 * deferred function-pointer attributes (noreturn), and propagate
 * type_accessed_syms for multi-TU replay.
 */
static inline void kr_die(void) {}

int kr_char(int);
int kr_char(x)
	typeof(typeof((void)&kr_die, (char)0)) x;
{
	return x;
}

int kr_uchar(int);
int kr_uchar(x)
	typeof(typeof((void)&kr_die, (unsigned char)0)) x;
{
	return x;
}

int kr_ushort(int);
int kr_ushort(x)
	typeof(typeof((void)&kr_die, (unsigned short)0)) x;
{
	return x;
}

int kr_bool(int);
int kr_bool(x)
	typeof(typeof((void)&kr_die, (_Bool)0)) x;
{
	return x;
}

int kr_bitint(int);
int kr_bitint(x)
	typeof(typeof((void)&kr_die, (signed _BitInt(8))0)) x;
{
	return x;
}

int kr_nr_attr(fp)
	typeof(typeof(&kr_die)) fp __attribute__((noreturn));
{
	_Static_assert(__builtin_has_attribute(fp, noreturn) == 1, "kr nr");
	fp = kr_die;
	return 0;
}

int kr_replay(a)
	T_kr_tu a;
{
	return a;
}

/*
 * check-name: typeof-nested-kr-replay-tu
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition -include ./typeof-nested-kr-replay-tu.inc ./typeof-nested-kr-replay-tu-tu1.inc $file
 *
 * check-error-start
typeof-nested-kr-replay-tu.c:38:5: error: symbol 'kr_bitint' redeclared with different type (incompatible argument 1 (different base types)):
typeof-nested-kr-replay-tu.c:38:5:    int extern [addressable] [signed] [toplevel] kr_bitint( ... )
typeof-nested-kr-replay-tu.c:37:5: note: previously declared as:
typeof-nested-kr-replay-tu.c:37:5:    int extern [addressable] [signed] [toplevel] kr_bitint( ... )
typeof-nested-kr-replay-tu.c:48:12: warning: incorrect type in assignment (different modifiers)
typeof-nested-kr-replay-tu.c:48:12:    expected void ( [noreturn] *fp )( ... )
typeof-nested-kr-replay-tu.c:48:12:    got void ( * )( ... )
typeof-nested-kr-replay-tu.c: note: in included file (through builtin):
./typeof-nested-kr-replay-tu.inc:3:18: warning: incorrect type in initializer (different base types)
./typeof-nested-kr-replay-tu.inc:3:18:    expected int *p
./typeof-nested-kr-replay-tu.inc:3:18:    got int
 * check-error-end
 */
