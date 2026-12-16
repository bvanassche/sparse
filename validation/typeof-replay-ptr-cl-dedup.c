/*
 * Verify clear_replayed_typeof_warnings_rec() crosses SYM_PTR for compound
 * literal pointees so dereferencing typeof(&compound_literal) does not
 * duplicate warnings already emitted by typeof replay.
 */
struct Flex {
	int n;
	int a[];
};

typedef typeof(&(struct { struct Flex a[2]; }){ 0 }) T_ptr_struct_cl;

int f0(void)
{
	(void)undef_s42;
	return (int)sizeof(T_ptr_struct_cl);
}

int f1(void)
{
	return (int)sizeof(T_ptr_struct_cl);
}

int f2(void)
{
	return (int)sizeof(*(T_ptr_struct_cl)0);
}

/*
 * check-name: typeof-replay-ptr-cl-dedup
 * check-command: sparse -m64 -std=gnu23 -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
typeof-replay-ptr-cl-dedup.c:15:15: error: undefined identifier 'undef_s42'
typeof-replay-ptr-cl-dedup.c:11:40: warning: array of flexible structures
 * check-error-end
 */
