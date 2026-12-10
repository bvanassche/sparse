/*
 * An undefined identifier in a preprocessor conditional evaluates to zero,
 * also if it is an operand of '?:', '||' or '&&'.
 */
#if UNDEF1 ? 1 : 0
ternary_wrong
#else
ternary_ok
#endif
#if UNDEF2 ? 0 : 1
ternary2_ok
#endif
#if UNDEF3 || 0
or_wrong
#else
or_ok
#endif
#if UNDEF4 && 1
and_wrong
#else
and_ok
#endif
#if !UNDEF5
not_ok
#endif
/*
 * check-name: undefined identifier in a preprocessor conditional
 * check-command: sparse -E $file
 *
 * check-output-start

ternary_ok
ternary2_ok
or_ok
and_ok
not_ok
 * check-output-end
 */
