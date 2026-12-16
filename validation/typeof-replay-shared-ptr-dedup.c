/*
 * Verify typeof and static compound-literal suppressed-warning replay cases:
 * 1. Replaying typeof(ptr_member) must not clear pending warnings on the
 *    shared anonymous pointee type.
 * 2. Replaying typeof(*(int (*)[...])0) must clear inner SYM_ARRAY
 *    raw_type_expr so the warning is emitted once.
 * 3. Suppressed replay errors inside typeof must not prevent clearing
 *    already-replayed warnings on the resulting type.
 * 4. Replaying a static compound literal from uneval_decl must not
 *    duplicate warnings or errors across unevaluated and live calls.
 */
typedef unsigned int __attribute__((bitwise)) be32;

struct Flex {
	int n;
	int a[];
};

struct Box {
	struct Flex (*p)[2];
};

struct Holder {
	typeof(((struct Box *)0)->p) q;
};

int test_shared_ptr_err(void)
{
	(void)undef_shared;
	return (int)sizeof(*((struct Box *)0)->p) + (int)sizeof(struct Holder);
}

int test_shared_ptr_live(void)
{
	struct Box b;

	(void)sizeof(struct Holder);
	return (int)sizeof(*b.p);
}

typedef typeof(*(int (*)[((be32)0 == 1) + 1])0) T_arr;

int test_inner_array_err(void)
{
	(void)undef_arr;
	return (int)sizeof(T_arr);
}

int test_inner_array_live(void)
{
	return (int)sizeof(T_arr);
}

typedef typeof((struct Flex[2]){ [0] = { .n = (1 + (void)0) } }) T_err;

int test_err_sup(void)
{
	(void)undef_err;
	return (int)sizeof(T_err);
}

int test_err_live(void)
{
	return (int)sizeof(T_err) + (int)sizeof(T_err);
}

static inline int cl_helper(void)
{
	return (static const int){ (be32)1 };
}

int test_cl_uneval_err(void)
{
	(void)undef_cl;
	int a[__builtin_constant_p(cl_helper()) + 1];
	return (int)sizeof(a);
}

int test_cl_uneval_live(void)
{
	int r = 0;

	r += cl_helper();
	r += cl_helper();
	r += cl_helper();
	return r;
}

static inline int cl_helper_live_uneval(void)
{
	return (static const int){ (be32)2 };
}

int test_cl_live_uneval_dedup(void)
{
	return __builtin_constant_p(cl_helper_live_uneval()) +
	       __builtin_constant_p(cl_helper_live_uneval()) +
	       cl_helper_live_uneval();
}

static inline int cl_err_helper(void)
{
	return (static const int){ 1 + (void)0 };
}

int test_cl_err_uneval_sup(void)
{
	(void)undef_cl_err;
	int a[__builtin_constant_p(cl_err_helper()) + 1];
	return (int)sizeof(a);
}

int test_cl_err_uneval_live(void)
{
	return cl_err_helper();
}

/*
 * check-name: typeof-replay-shared-ptr-dedup
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
typeof-replay-shared-ptr-dedup.c:29:15: error: undefined identifier 'undef_shared'
typeof-replay-shared-ptr-dedup.c:20:25: warning: array of flexible structures
typeof-replay-shared-ptr-dedup.c:45:15: error: undefined identifier 'undef_arr'
typeof-replay-shared-ptr-dedup.c:41:28: warning: restricted be32 degrades to integer
typeof-replay-shared-ptr-dedup.c:58:15: error: undefined identifier 'undef_err'
typeof-replay-shared-ptr-dedup.c:54:50: error: incompatible types for operation (+):
typeof-replay-shared-ptr-dedup.c:54:50:    int
typeof-replay-shared-ptr-dedup.c:54:50:    void
typeof-replay-shared-ptr-dedup.c:54:50: error: non-constant initializer for static object
typeof-replay-shared-ptr-dedup.c:54:28: warning: array of flexible structures
typeof-replay-shared-ptr-dedup.c:74:15: error: undefined identifier 'undef_cl'
typeof-replay-shared-ptr-dedup.c:108:15: error: undefined identifier 'undef_cl_err'
typeof-replay-shared-ptr-dedup.c:103:38: error: incompatible types for operation (+):
typeof-replay-shared-ptr-dedup.c:103:38: error: non-constant initializer for static object
typeof-replay-shared-ptr-dedup.c:69:37: warning: cast to restricted be32
typeof-replay-shared-ptr-dedup.c:69:37: warning: incorrect type in initializer (different base types)
typeof-replay-shared-ptr-dedup.c:69:37:    expected int static const
typeof-replay-shared-ptr-dedup.c:69:37:    got restricted be32 [usertype]
typeof-replay-shared-ptr-dedup.c:91:37: warning: cast to restricted be32
typeof-replay-shared-ptr-dedup.c:91:37: warning: incorrect type in initializer (different base types)
typeof-replay-shared-ptr-dedup.c:91:37:    expected int static const
typeof-replay-shared-ptr-dedup.c:91:37:    got restricted be32 [usertype]
 * check-error-end
 */
