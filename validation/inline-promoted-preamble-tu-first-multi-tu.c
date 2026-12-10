int (*get_prom(void))(int)
{
	return prom_fn;
}

/*
 * check-name: inline-promoted-preamble-tu-first-multi-tu
 * check-command: test-linearize -Wno-decl -include ./inline-promoted-preamble-tu-first-multi-tu.inc ./inline-promoted-preamble-tu-first-multi-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^prom_fn:$
 * check-output-pattern(1): ^p1:$
 * check-output-pattern(1): ^get_prom:$
 */
