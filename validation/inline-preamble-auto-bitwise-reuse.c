/*
 * Calling a preamble inline function twice in the same translation unit when
 * a static local initializer introduces a local restricted or tag type must
 * reuse the TU-local cloned tag cleanly across both expansions.
 */
int call18_twice(void)
{
	return fn18() + fn18();
}

/*
 * check-name: inline-preamble-auto-bitwise-reuse
 * check-command: sparse -Wbitwise -Wno-decl -include ./inline-preamble-auto-bitwise-reuse.inc $file
 */
