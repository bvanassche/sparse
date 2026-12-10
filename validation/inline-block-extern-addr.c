/*
 * Taking the address of a static inline function through a block-scope
 * extern redeclaration (MOD_STATIC | MOD_EXTERN) must forward to the inline
 * definition in both single-TU and multi-TU -include preamble builds.
 */
static inline int local_get_inl(int __user *u)
{
	__context__(lock, 1);
	return *u;
}

int f_local(int __user *u)
{
	extern int local_get_inl(int __user *);
	int (*p)(int __user *) = local_get_inl;

	return p(u);
}

static inline int pre_helper(int __user *u)
{
	return *u;
}

int f2(int __user *u)
{
	extern int pre_get_inl(int __user *);
	int (*p)(int __user *) = pre_get_inl;

	return p(u);
}

/*
 * check-name: inline-block-extern-addr
 * check-command: sparse -Wno-decl -Wcontext -include ./inline-block-extern-addr.inc ./inline-block-extern-addr-tu1.inc $file
 *
 * check-error-start
./inline-block-extern-addr-tu1.inc:3:17: warning: dereference of noderef expression
./inline-block-extern-addr-tu1.inc: note: in included file (through builtin):
./inline-block-extern-addr.inc:5:19: warning: context imbalance in 'pre_get_inl' - wrong count at exit
inline-block-extern-addr.c:9:17: warning: dereference of noderef expression
inline-block-extern-addr.c:6:19: warning: context imbalance in 'local_get_inl' - wrong count at exit
inline-block-extern-addr.c:22:17: warning: dereference of noderef expression
inline-block-extern-addr.c: note: in included file (through builtin):
./inline-block-extern-addr.inc:5:19: warning: context imbalance in 'pre_get_inl' - wrong count at exit
 * check-error-end
 */
