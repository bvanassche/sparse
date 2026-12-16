/*
 * bitwise_ptr_mismatch() must not strip unexamined SYM_ARRAY function
 * parameters to scalars at ptr_depth == 0 before the function is called.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

extern void fn_arr(be32 a[4]);
extern void fn_ptr(be32 *a);
extern void fn_scalar(be32 x);

void test_before_call(void)
{
	(void)(void (*)(be32))fn_arr;
	(void)(void (*)(be32 [4]))fn_scalar;
	(void)(void (*)(be32))fn_ptr;
	(void)(void (*)(be32 *))fn_scalar;
}

void test_after_call(be32 arr[4])
{
	fn_arr(arr);
	(void)(void (*)(be32))fn_arr;
}

/*
 * check-name: bitwise-ptr-unexamined-array-param
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl $file
 *
 * check-error-start
bitwise-ptr-unexamined-array-param.c:14:16: warning: cast to void ( * )( ... )
bitwise-ptr-unexamined-array-param.c:15:16: warning: cast to void ( * )( ... )
bitwise-ptr-unexamined-array-param.c:16:16: warning: cast to void ( * )( ... )
bitwise-ptr-unexamined-array-param.c:17:16: warning: cast to void ( * )( ... )
bitwise-ptr-unexamined-array-param.c:23:16: warning: cast to void ( * )( ... )
 * check-error-end
 */
