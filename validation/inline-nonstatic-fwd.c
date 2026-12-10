/*
 * Taking the address of a non-static inline function via a forward
 * declaration, or via a trailing declaration of a preamble definition, must
 * evaluate, expand and linearize the definition, including -Wcontext, like
 * taking the address of the definition itself does.
 */
static int (*p3)(int __user *) = hook;
inline int hook(int __user *u)
{
	__context__(lock, 1);
	return *u;
}

inline int bar(int __user *u)
{
	__context__(lock, 1);
	return *u;
}
static int (*q3)(int __user *) = foo;

/*
 * check-name: inline-nonstatic-fwd
 * check-command: sparse -Wcontext -Wno-decl -include ./inline-nonstatic-fwd-tu.inc $file
 *
 * check-error-start
inline-nonstatic-fwd.c:11:17: warning: dereference of noderef expression
inline-nonstatic-fwd.c:8:12: warning: context imbalance in 'hook' - wrong count at exit
inline-nonstatic-fwd.c:17:17: warning: dereference of noderef expression
inline-nonstatic-fwd.c: note: in included file (through builtin):
./inline-nonstatic-fwd-tu.inc:7:12: warning: context imbalance in 'foo' - wrong count at exit
 * check-error-end
 */
