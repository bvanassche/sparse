/*
 * Nested typeof(typeof(...)) over pointer-target-examining expressions
 * (?:, Elvis ?:, ==, <, =, casts, defined-callee call arguments, and
 * compound-literal initializers) must be deferred so an -include preamble
 * does not examine struct pointees at parse time or emit duplicate
 * diagnostics (command-line: + TU2) across translation units.
 */

int tu2_main(void)
{
	return used_in_tu2();
}

/*
 * check-name: typeof-nested-ptr-ops
 * check-command: sparse -Wno-decl -include typeof-nested-ptr-ops.inc typeof-nested-ptr-ops-tu1.inc $file
 *
 * check-error-start
typeof-nested-ptr-ops.c: note: in included file (through builtin):
typeof-nested-ptr-ops.inc:5:18: warning: cast removes address space '<asn:1>' of expression
 * check-error-end
 */
