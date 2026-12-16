/*
 * restore_preamble_node() must preserve deferred_f_modifiers (such as
 * __attribute__((noreturn)) on typeof() functions) when refreshing a preamble
 * function declaration across TU1 and TU2.
 */
int f2(void)
{
	die_fn(0);
}

/*
 * check-name: preamble-typeof-noreturn-tu
 * check-command: test-linearize -std=gnu23 -Wno-decl -include linear/preamble-typeof-noreturn-tu.inc linear/preamble-typeof-noreturn-tu-tu0.inc linear/preamble-typeof-noreturn-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(3): unreachable
 * check-output-excludes: ret\\.32
 */
