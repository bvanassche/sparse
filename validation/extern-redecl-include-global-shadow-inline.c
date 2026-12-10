/*
 * Verify that TU2 inlines its own inline definition of f_inl() rather than
 * emitting a call to TU1's global_scope non-inline definition.
 */
int call_inl(int x)
{
	return f_inl(x);
}

inline int f_inl(int x)
{
	return x + 2;
}

/*
 * check-name: extern-redecl-include-global-shadow-inline
 * check-command: test-linearize -std=gnu11 -Wno-decl -include ./extern-redecl-include-global-shadow.inc ./extern-redecl-include-global-shadow-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: add\\.32.*\\$2
 * check-output-excludes: call\\.32.*f_inl
 */
