/*
 * Defining a preamble struct/union or plain preamble enum with tag attributes
 * in TU1 must snapshot its pre-definition state so TU0 probes suspended during
 * TU1 and TU2 do not see TU1 attributes.
 */
_Static_assert(_Alignof(enum E) == 16, "TU1 plain enum E align persists");

void tu2_call(int *p)
{
	call_s(p);
	call_e(p);
}

/*
 * check-name: preamble-tag-def-attr-isolation
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-tag-def-attr-isolation.inc preamble-tag-def-attr-isolation-tu0.inc preamble-tag-def-attr-isolation-tu1.inc $file
 */
