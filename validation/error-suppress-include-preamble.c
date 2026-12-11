/*
 * A parse error in a -include preamble must suppress downstream warnings in
 * that preamble while still reporting warnings in subsequent translation units.
 */
int warn_tu(void)
{
	int *q = 1;
	return !q;
}

/*
 * check-name: error-suppress-include-preamble
 * check-command: sparse -Wno-decl -include ./error-suppress-include-preamble.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
./error-suppress-include-preamble.inc:1:11: error: expression expected before ';'
error-suppress-include-preamble.c:7:18: warning: incorrect type in initializer (different base types)
error-suppress-include-preamble.c:7:18:    expected int *q
error-suppress-include-preamble.c:7:18:    got int
 * check-error-end
 */
