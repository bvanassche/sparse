/*
 * Multi-TU isolation of preamble enum declarations:
 * - TU1 redeclaring enum __bitwise on an undefined preamble unfixed enum must
 *   refresh enum_bitwise_tu_gen for both pre-tag and post-tag forms.
 * - TU0 collapsing a preamble SYM_RESTRICT typedef over a fixed-type enum must
 *   be reverted before TU1 so pre_bw_e remains bitwise in TU1.
 * - TU0 attribute mutations (aligned, noderef) on undefined preamble fixed-type
 *   enums must not leak into TU1.
 */
enum __attribute__((bitwise)) E_pre;
enum E_pre { A_pre = 1 };
int f_pre(void)
{
	return A_pre;
}

enum E_post __attribute__((bitwise));
enum E_post { A_post = 1 };
int f_post(void)
{
	return A_post;
}

int f_bw(pre_bw_e x)
{
	return x;
}

_Static_assert(_Alignof(enum E_al) == 1, "E_al alignment must not leak");

int f_nd(enum E_nd *p)
{
	return *p;
}

/*
 * check-name: preamble-enum-bitwise-tu-reset
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-enum-bitwise-tu-reset.inc ./preamble-enum-bitwise-tu-reset-tu0.inc $file
 *
 * check-error-start
preamble-enum-bitwise-tu-reset.c:14:16: warning: incorrect type in return expression (different base types)
preamble-enum-bitwise-tu-reset.c:14:16:    expected int
preamble-enum-bitwise-tu-reset.c:14:16:    got restricted E_pre
preamble-enum-bitwise-tu-reset.c:21:16: warning: incorrect type in return expression (different base types)
preamble-enum-bitwise-tu-reset.c:21:16:    expected int
preamble-enum-bitwise-tu-reset.c:21:16:    got restricted E_post
preamble-enum-bitwise-tu-reset.c:26:16: warning: incorrect type in return expression (different base types)
preamble-enum-bitwise-tu-reset.c:26:16:    expected int
preamble-enum-bitwise-tu-reset.c:26:16:    got restricted E_bw [usertype] x
 * check-error-end
 */
