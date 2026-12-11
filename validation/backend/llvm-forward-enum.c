/*
 * Forward-declared enums referenced before definition must not cache a
 * default 32-bit integer LLVM type in sym->aux that hides the actual
 * underlying integer width once defined, nor lower incomplete enums as void.
 */
enum E;
extern enum E *gep;

enum E *id_ep(enum E *p)
{
	return p;
}

enum E {
	E_VAL = 1ULL << 40,
};

enum E ret_e(enum E x)
{
	return x;
}

enum E g_e = E_VAL;

enum Small;
extern enum Small *gsp;

enum Small {
	S_A = 1,
};

enum Small ret_small(enum Small x)
{
	return x;
}

enum Inc;
extern enum Inc fn_inc(enum Inc);

void *take_inc(void)
{
	return fn_inc;
}

/*
 * check-name: llvm-forward-enum
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_e = global i64 1099511627776
 * check-output-contains: define i64 @ret_e(i64
 * check-output-contains: define i32 @ret_small(i32
 * check-output-contains: declare i32 @fn_inc(i32)
 */
