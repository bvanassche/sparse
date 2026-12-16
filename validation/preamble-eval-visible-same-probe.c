/*
 * Preamble parse-time readonly probes referencing an unprototyped symbol with
 * a visible_same chain (fp_vp) must clone visible_same so bw_vp_t is not
 * examined and frozen during preamble parsing.
 */
struct sf_vp {
	int x;
} __attribute__((address_space(1)));

_Static_assert(sizeof(bw_vp_t) == 8, "bw_vp_t must be 8");

/*
 * check-name: preamble-eval-visible-same-probe
 * check-command: sparse -m64 -std=gnu11 -Wbitwise -Wno-decl -include ./preamble-eval-visible-same-probe.inc $file
 */
