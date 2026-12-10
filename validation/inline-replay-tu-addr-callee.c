/*
 * A preamble inline wrapper that takes the address of an inline helper that
 * is defined in each translation unit must diagnose the helper of each
 * translation unit exactly once, like a single-TU run does.
 */
static inline int shook(int __user *u)
{
	return *u + 3 / 0;
}
static int (*p3)(int __user *) = swrapper;

/*
 * check-name: inline-replay-tu-addr-callee
 * check-command: sparse -Wno-decl -include ./inline-replay-tu-addr-callee.inc ./inline-replay-tu-addr-callee-tu1.inc ./inline-replay-tu-addr-callee-tu2.inc $file
 *
 * check-error-start
./inline-replay-tu-addr-callee-tu1.inc:3:17: warning: dereference of noderef expression
./inline-replay-tu-addr-callee-tu1.inc:3:23: warning: division by zero
./inline-replay-tu-addr-callee-tu2.inc:3:17: warning: dereference of noderef expression
./inline-replay-tu-addr-callee-tu2.inc:3:23: warning: division by zero
inline-replay-tu-addr-callee.c:8:17: warning: dereference of noderef expression
inline-replay-tu-addr-callee.c:8:23: warning: division by zero
 * check-error-end
 */
