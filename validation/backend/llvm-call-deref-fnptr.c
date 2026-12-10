/*
 * Calling through an explicitly dereferenced function pointer expression
 * (such as (*get_fn())(x), (**fpp)(x), (***fppp)(x), (*s->get())(x), or
 * (*(int (*)(int))addr)(x)) passes a SYM_FN type to get_operand() /
 * value_to_pvalue() / val_to_value(). Wrap LLVMFunctionTypeKind as a pointer
 * type instead of emitting invalid bitcast/inttoptr instructions to a raw
 * function type, and run get_operand() for PSEUDO_ARG/PSEUDO_VAL callees too.
 */

typedef int (*fn_t)(int);

struct ops {
	fn_t (*get)(void);
};

static int add1(int x)
{
	return x + 1;
}

static int mul2(int x)
{
	return x * 2;
}

static fn_t get_fn(void)
{
	return add1;
}

static fn_t get_mul2(void)
{
	return mul2;
}

int call_ret_deref(int x)
{
	return (*get_fn())(x);
}

int call_pp_deref(fn_t *fpp, int x)
{
	return (**fpp)(x);
}

int call_ppp_deref(fn_t **fppp, int x)
{
	return (***fppp)(x);
}

int call_struct_deref(struct ops *s, int x)
{
	return (*s->get())(x);
}

int call_addr_arg_deref(unsigned long addr, int x)
{
	return (*(int (*)(int))addr)(x);
}

int call_addr_reg_deref(unsigned long addr, unsigned long off, int x)
{
	return (*(int (*)(int))(addr + off))(x);
}

int call_phi_deref(int c, int x)
{
	fn_t fp;

	if (c)
		fp = get_fn();
	else
		fp = get_mul2();
	return (*fp)(x);
}

int call_const_addr_deref(int x)
{
	return (*(int (*)(int))0x1000)(x);
}

/*
 * check-name: llvm-call-deref-fnptr
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: bitcast
 * check-output-contains: define i32 @call_ret_deref(
 * check-output-contains: define i32 @call_pp_deref(
 * check-output-contains: define i32 @call_ppp_deref(
 * check-output-contains: define i32 @call_struct_deref(
 * check-output-contains: define i32 @call_addr_arg_deref(
 * check-output-contains: define i32 @call_addr_reg_deref(
 * check-output-contains: define i32 @call_phi_deref(
 * check-output-contains: define i32 @call_const_addr_deref(
 * check-output-pattern(8): call i32 [^@]
 * check-output-pattern(2): inttoptr i[0-9]* %
 * check-output-contains: call i32 inttoptr (
 */
