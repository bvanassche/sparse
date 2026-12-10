/*
 * Taking the address of a non-static inline function via a forward
 * declaration, or via a trailing declaration of a preamble definition, must
 * evaluate, expand and linearize the definition of the current translation
 * unit, with identical diagnostics in a single-TU run and in each
 * translation unit of a multi-TU run, including -Wcontext.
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
 * check-name: inline-nonstatic-fwd-tu
 * check-command: sparse -Wcontext -Wno-decl -include ./inline-nonstatic-fwd-tu.inc ./inline-nonstatic-fwd-tu-tu1.inc ./inline-nonstatic-fwd-tu-tu2.inc $file
 *
 * check-error-start
./inline-nonstatic-fwd-tu-tu1.inc:5:17: warning: dereference of noderef expression
./inline-nonstatic-fwd-tu-tu1.inc:2:12: warning: context imbalance in 'hook' - wrong count at exit
./inline-nonstatic-fwd-tu-tu1.inc:11:17: warning: dereference of noderef expression
./inline-nonstatic-fwd-tu-tu1.inc: note: in included file (through builtin):
./inline-nonstatic-fwd-tu.inc:7:12: warning: context imbalance in 'foo' - wrong count at exit
./inline-nonstatic-fwd-tu-tu2.inc:5:17: warning: dereference of noderef expression
./inline-nonstatic-fwd-tu-tu2.inc:2:12: warning: context imbalance in 'hook' - wrong count at exit
./inline-nonstatic-fwd-tu-tu2.inc:11:17: warning: dereference of noderef expression
./inline-nonstatic-fwd-tu-tu2.inc: note: in included file (through builtin):
./inline-nonstatic-fwd-tu.inc:7:12: warning: context imbalance in 'foo' - wrong count at exit
inline-nonstatic-fwd-tu.c:12:17: warning: dereference of noderef expression
inline-nonstatic-fwd-tu.c:9:12: warning: context imbalance in 'hook' - wrong count at exit
inline-nonstatic-fwd-tu.c:18:17: warning: dereference of noderef expression
inline-nonstatic-fwd-tu.c: note: in included file (through builtin):
./inline-nonstatic-fwd-tu.inc:7:12: warning: context imbalance in 'foo' - wrong count at exit
 * check-error-end
 */
