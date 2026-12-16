/*
 * Block-scope typedef and extern typeof declarations inside a preamble inline
 * function must be copied cleanly per expansion without triggering
 * preamble_raw_fn capture or stale non-toplevel cloning.
 */
struct fwd17 {
	long long x;
};
long long local_ext17 = 1;

int u17_tu2(void)
{
	return fn17();
}

/*
 * check-name: inline-preamble-local-typeof-unreplaced
 * check-command: test-linearize -Wno-decl -include ./inline-preamble-local-typeof-unreplaced.inc ./inline-preamble-local-typeof-unreplaced-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$8
 */
