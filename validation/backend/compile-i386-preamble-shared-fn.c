/*
 * A non-static inline function defined in the -include preamble and promoted
 * in the translation unit appears in both preamble and list; compile must
 * emit it only once.
 */
extern inline int shared_fn(void);

int caller(void)
{
	return shared_fn();
}

/*
 * check-name: compile-i386-preamble-shared-fn
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-shared-fn.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^shared_fn:$
 * check-output-pattern(1): ^caller:$
 */
