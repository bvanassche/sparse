/*
 * Jumping past an automatic or register local declaration in a dead constant
 * switch case enters its scope without executing its initializer, so live
 * references in a later case must not replay the dead initializer warning.
 * Persistent and compile-time storage locals (static, _Thread_local,
 * constexpr) must still replay their initializer warnings.
 */
typedef unsigned int __attribute__((bitwise)) be32;

int f_auto_reg(be32 b)
{
	switch (1) {
	case 0:
		int x = (int)b;
		register int rx = (int)b;
		return x + rx;
	case 1:
		x = 42;
		rx = 43;
		return x + rx;
	}
	return 0;
}

int f_persistent(void)
{
	switch (1) {
	case 0:
		static int sx = (int)(be32)0;
		static _Thread_local int tx = (int)(be32)0;
		constexpr int cx = (int)(be32)0;
		return sx + tx + cx;
	case 1:
		return sx + tx + cx;
	}
	return 0;
}

/*
 * check-name: c23-switch-dead-case-auto-local
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-switch-dead-case-auto-local.c:29:34: warning: cast from restricted be32
c23-switch-dead-case-auto-local.c:30:48: warning: cast from restricted be32
c23-switch-dead-case-auto-local.c:31:37: warning: cast from restricted be32
 * check-error-end
 */
