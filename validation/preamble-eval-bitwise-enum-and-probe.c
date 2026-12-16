/*
 * Preamble parse-time evaluation of bitwise enum constants (E_EP_VAL) and
 * plain-typed constexpr symbols (c_ep_sz) in enum/_Static_assert/_Alignas must
 * not examine or freeze shared TU-dependent bw_ep_t, while preserving bw_ep_t
 * identity on E_EP_VAL in direct and inline uses.
 */
struct sf_ep {
	int x;
} __attribute__((address_space(1)));

_Static_assert(sizeof(bw_ep_t) == 8, "bw_ep_t must be 8");
_Static_assert(sizeof(E_EP_VAL) == 8, "E_EP_VAL must be 8");

bw_ep_t ok_direct(void)
{
	return E_EP_VAL;
}

bw_ep_t ok_inline(void)
{
	return get_ep_inl();
}

int bad_return(void)
{
	return E_EP_VAL;
}

/*
 * check-name: preamble-eval-bitwise-enum-and-probe
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-eval-bitwise-enum-and-probe.inc $file
 *
 * check-error-start
preamble-eval-bitwise-enum-and-probe.c:26:16: warning: incorrect type in return expression (different base types)
preamble-eval-bitwise-enum-and-probe.c:26:16:    expected int
preamble-eval-bitwise-enum-and-probe.c:26:16:    got restricted bw_ep_t
 * check-error-end
 */
