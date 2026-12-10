int tu2_live_cl(void)
{
	return *pre_live_static_cl() + *pre_live_static_cl_nested() +
	       (pre_live_auto_vs_static() == pre_live_static_cl()) +
	       *pre_take() + pre_sz;
}

/*
 * check-name: inline-preamble-live-static-cl
 * check-command: test-linearize -Wno-decl -std=gnu23 -include ./inline-preamble-live-static-cl.inc ./inline-preamble-live-static-cl-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: tu1_live_cl:
 * check-output-contains: tu2_live_cl:
 * check-output-excludes: bad type
 */
