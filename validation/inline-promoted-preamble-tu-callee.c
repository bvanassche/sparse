/*
 * An inline definition in the -include preamble that has been promoted to an
 * external definition may call functions that are only defined in the
 * translation unit. Verify that it is evaluated once, after the translation
 * unit has been parsed: no "marked inline, but without a definition" error
 * and no duplicate context imbalance warning.
 */
inline int tu_inl(int x)
{
	return x + 10;
}

static int tu_static(int x)
{
	return x + 20;
}

int call_f(int x)
{
	return pre_f(x);
}

int (*get_g(void))(int)
{
	return pre_g;
}

/*
 * check-name: inline-promoted-preamble-tu-callee
 * check-command: sparse -Wno-decl -include ./inline-promoted-preamble-tu-callee.inc $file
 *
 * check-error-start
inline-promoted-preamble-tu-callee.c: note: in included file (through builtin):
./inline-promoted-preamble-tu-callee.inc:10:12: warning: context imbalance in 'pre_g' - wrong count at exit
 * check-error-end
 */
