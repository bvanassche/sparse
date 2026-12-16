/*
 * _Static_assert inside an inline function referencing restricted parameters,
 * constexpr locals, typeof, and compound literals must probe a readonly clone
 * sharing one probe_sym_map without mutating the inline body's types across
 * inlining or -Wbitwise checking.
 */
struct sf12 {
	int a;
} __attribute__((address_space(1)));

int use12(be32 x, int y)
{
	return fn12_param(x, y);
}

int use12_sz(void)
{
	return fn12_sz();
}

/*
 * check-name: inline-preamble-static-assert-restrict
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-static-assert-restrict.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$8
 */
