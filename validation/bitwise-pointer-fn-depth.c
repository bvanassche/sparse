/*
 * bitwise_ptr_mismatch() must only peel one SYM_PTR against bare SYM_FN at
 * ptr_depth == 0 (function-to-pointer decay) and must diagnose arbitrary
 * function-pointer indirection-depth mismatches under -Wbitwise-pointer.
 */
typedef unsigned int __attribute__((bitwise)) be32;

void fn_arg(be32 x);

void test_fn_depth(void (*fp)(be32), void (**fpp)(be32), void (***fppp)(be32))
{
	(void)(void (*)(be32))fpp;
	(void)(void (*)(be32))fppp;
	(void)(void (**)(be32))fn_arg;
	(void)(void (***)(be32))fn_arg;
	(void)(void (**)(be32))fppp;

	/* Valid function-to-pointer decay and matching depths stay quiet. */
	(void)(void (*)(be32))fn_arg;
	(void)(void (*)(be32))fp;
	(void)(void (**)(be32))fpp;
}

/*
 * check-name: bitwise-pointer-fn-depth
 * check-command: sparse -std=gnu11 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
bitwise-pointer-fn-depth.c:12:16: warning: cast to void ( * )( ... )
bitwise-pointer-fn-depth.c:13:16: warning: cast to void ( * )( ... )
bitwise-pointer-fn-depth.c:14:16: warning: cast to void ( ** )( ... )
bitwise-pointer-fn-depth.c:15:16: warning: cast to void ( *** )( ... )
bitwise-pointer-fn-depth.c:16:16: warning: cast to void ( ** )( ... )
 * check-error-end
 */
