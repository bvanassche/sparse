/*
 * An inline definition in the -include preamble that has been promoted to an
 * external definition may call functions that are only defined in the
 * translation unit. Verify that it is evaluated and linearized once, after
 * the translation unit has been parsed, with no "marked inline, but without
 * a definition" error (pre_g uses unbalanced __context__(1), so pass
 * -Wno-context).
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
 * check-name: inline-promoted-preamble-tu-callee-linear
 * check-command: test-linearize -Wno-decl -Wno-context -include ./inline-promoted-preamble-tu-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^pre_f:$
 * check-output-pattern(1): ^pre_g:$
 */
