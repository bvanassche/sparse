/*
 * Caching sym->preamble_tu0_fn in an intermediate plain TU must snapshot
 * fixed-type preamble enums rather than keeping a live reference that later
 * mutates when a subsequent TU marks the enum bitwise.
 */
enum __attribute__((bitwise)) E : unsigned char { E1 = 1 };

void use_tu2(void)
{
	enum E e = E1;

	call_f_tu0();
	f_tu0(e);
}

/*
 * check-name: preamble-tu0-fn-sig-plain-then-bitwise
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-fn-sig-plain-then-bitwise.inc preamble-tu0-fn-sig-plain-then-bitwise-tu0.inc preamble-tu0-fn-sig-plain-then-bitwise-tu1.inc $file
 *
 * check-error-start
preamble-tu0-fn-sig-plain-then-bitwise.c:13:15: warning: incorrect type in argument 1 (different base types)
preamble-tu0-fn-sig-plain-then-bitwise.c:13:15:    expected unsigned char enum E x
preamble-tu0-fn-sig-plain-then-bitwise.c:13:15:    got restricted E enum E e
 * check-error-end
 */
