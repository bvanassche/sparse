/*
 * Redeclaring GCC builtins with their documented prototypes must not trigger
 * false redeclaration errors, and redeclaring polymorphic ret_type=NULL
 * builtins must report a type mismatch without crashing.
 */
extern void __atomic_clear(volatile void *, int);
extern __UINT32_TYPE__ __builtin_bswap32(__UINT32_TYPE__);
extern __UINT64_TYPE__ __builtin_bswap64(__UINT64_TYPE__);
extern int __builtin_clz(unsigned int);
extern int __builtin_clzl(unsigned long);
extern int __builtin_clzll(unsigned long long);
extern int __builtin_ctz(unsigned int);
extern int __builtin_ctzl(unsigned long);
extern int __builtin_ctzll(unsigned long long);
extern char *__builtin_stpcpy(char *, const char *);
extern char *__builtin_stpncpy(char *, const char *, __SIZE_TYPE__);
extern int __builtin_va_arg_pack_len(void);
extern void __sync_synchronize(void);

static int block_builtin_decls(unsigned int x)
{
	extern int __builtin_clz(unsigned int);
	extern int __builtin_ctz(unsigned int);
	return __builtin_clz(x) + __builtin_ctz(x);
}

/* Polymorphic ret_type=NULL builtins: clean error, no SIGSEGV. */
extern int __atomic_load_n(const volatile void *, int);
static void block_atomic(void)
{
	extern int __atomic_load_n(const volatile void *, int);
}
extern int __builtin_constant_p(...);
extern int __builtin_choose_expr(...);

/*
 * check-name: extern-redecl-builtin
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
extern-redecl-builtin.c:28:12: error: symbol '__atomic_load_n' redeclared with different type (different types):
extern-redecl-builtin.c:28:12:    int extern [addressable] [signed] [toplevel] __atomic_load_n( ... )
extern-redecl-builtin.c: note: in included file:
builtin:0:0: note: previously declared as:
builtin:0:0:    [toplevel] __atomic_load_n( ... )
extern-redecl-builtin.c:31:20: error: symbol '__atomic_load_n' redeclared with different type (different types):
extern-redecl-builtin.c:31:20:    int extern [signed] __atomic_load_n( ... )
builtin:0:0: note: previously declared as:
builtin:0:0:    [toplevel] __atomic_load_n( ... )
extern-redecl-builtin.c:33:12: error: symbol '__builtin_constant_p' redeclared with different type (different types):
extern-redecl-builtin.c:33:12:    int extern [addressable] [signed] [toplevel] __builtin_constant_p( ... )
builtin:0:0: note: previously declared as:
builtin:0:0:    [toplevel] __builtin_constant_p( ... )
extern-redecl-builtin.c:34:12: error: symbol '__builtin_choose_expr' redeclared with different type (different types):
extern-redecl-builtin.c:34:12:    int extern [addressable] [signed] [toplevel] __builtin_choose_expr( ... )
builtin:0:0: note: previously declared as:
builtin:0:0:    [toplevel] __builtin_choose_expr( ... )
 * check-error-end
 */
