enum __attribute__((bitwise)) E : unsigned short;
bw_t force_collapse;

int tu1_fn(bw_t a)
{
	return check_fouled(a);
}

/*
 * check-name: preamble-fouled-copy-collapse
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-fouled-copy-collapse.inc preamble-fouled-copy-collapse-tu0.inc $file
 *
 * check-error-start
preamble-fouled-copy-collapse-tu0.inc: note: in included file (through builtin):
preamble-fouled-copy-collapse.inc:11:17: warning: incorrect type in initializer (different base types)
preamble-fouled-copy-collapse.inc:11:17:    expected int z
preamble-fouled-copy-collapse.inc:11:17:    got fouled restricted bw_t [signed] x
preamble-fouled-copy-collapse.inc:14:16: warning: restricted bw_t degrades to integer
preamble-fouled-copy-collapse.inc:14:21: warning: restricted bw_t degrades to integer
preamble-fouled-copy-collapse.c: note: in included file (through builtin):
preamble-fouled-copy-collapse.inc:11:17: warning: incorrect type in initializer (different base types)
preamble-fouled-copy-collapse.inc:11:17:    expected int z
preamble-fouled-copy-collapse.inc:11:17:    got fouled restricted E [signed] x
preamble-fouled-copy-collapse.inc:14:16: warning: restricted E degrades to integer
preamble-fouled-copy-collapse.inc:14:21: warning: restricted E degrades to integer
 * check-error-end
 */
