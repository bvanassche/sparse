/*
 * An extern inline definition in TU1 recorded on a -include preamble
 * declaration must not be inlined in TU2.
 */
int tu2_call(void)
{
	return pre_ext_inl();
}

/*
 * check-name: extern-redecl-include-extern-inline-tu
 * check-command: test-linearize -Wno-decl -include ./extern-redecl-include-extern-inline-tu.inc ./extern-redecl-include-extern-inline-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: call\\.32.*pre_ext_inl
 * check-error-start
extern-redecl-include-extern-inline-tu.c:7:27: error: marked inline, but without a definition
 * check-error-end
 */
