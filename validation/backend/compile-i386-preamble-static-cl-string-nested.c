/*
 * Static compound literals in an -include preamble containing string literals
 * and nested static compound literals must match string contents and paired
 * nested CLs in compile-i386 so the TU shares the preamble emission.
 */
const struct Outer *tu1_fn(void)
{
	return get_outer();
}

/*
 * check-name: compile-i386-preamble-static-cl-string-nested
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-static-cl-string-nested.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.string	"nested"
 * check-output-pattern(1): \\.string	"hello"
 * check-output-pattern(2): \\.size	\\.L
 */
