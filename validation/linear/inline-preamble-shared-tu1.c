/*
 * A preamble static inline function already emitted in the shared preamble
 * for TU1 and without non-preamble callees must not be linearized a second
 * time during late replay in TU1.
 */
int tu1(void)
{
	return pre_get() == get_leaf();
}

/*
 * check-name: linear-inline-preamble-shared-tu1
 * check-command: test-linearize -Wno-decl -include linear/inline-preamble-shared-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^leaf:$
 * check-output-pattern(1): ^pre_get:$
 * check-output-pattern(1): ^tu1:$
 */
