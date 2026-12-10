static int s_val(void)
{
	return 99;
}

int tu2_f(void)
{
	return use_s();
}

/*
 * check-name: multi-tu-preamble-static-tu1
 * check-command: test-linearize -Wno-decl -include multi-tu-preamble-static-tu1.inc multi-tu-preamble-static-tu1-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$42
 * check-output-contains: ret\\.32 *\\$99
 */
