/*
 * Deferred duplicate checks on TU-dependent preamble chains, composite
 * prototype inheritance on preamble typeof-redeclared function typedefs in
 * TU1+, and visible_same function-pointer signatures (prototyped then
 * unprototyped) must stay isolated and up to date across translation units.
 */
struct sf5 {
	int x;
} __attribute__((address_space(1)));

void tu1_use5(fn5b_t *p, bw5_t x)
{
	fn5a(1ULL);
	fp6(x);
	p(1);
	p();
	p("hi");
}

_Static_assert(sizeof(bw5_t) == 8 && sizeof(struct box5) == 8, "tu1");

/*
 * check-name: preamble-deferred-dup-and-fn-proto
 * check-command: sparse -m64 -std=gnu11 -Wbitwise -Wno-decl -include ./preamble-deferred-dup-and-fn-proto.inc ./preamble-deferred-dup-and-fn-proto-tu0.inc $file
 *
 * check-error-start
preamble-deferred-dup-and-fn-proto.c:16:10: error: not enough arguments for function p
preamble-deferred-dup-and-fn-proto.c:17:11: warning: non size-preserving pointer to integer cast
 * check-error-end
 */
