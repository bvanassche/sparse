/*
 * When an out-of-line preamble static inline function takes the address of a
 * static inline function defined only in the translation unit, emitting the
 * deferred preamble function must also drain translation_unit_used_list.
 */
static inline int tu_hook(int x)
{
	return x + 10;
}

int call_pre(int x)
{
	return pre_get()(x);
}

/*
 * check-name: compile-i386-preamble-late-used
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-late-used.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^hook_leaf:$
 * check-output-pattern(1): ^tu_hook:$
 */
