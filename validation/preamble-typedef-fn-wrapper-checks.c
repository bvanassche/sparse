/*
 * Anonymous SYM_NODE wrappers created for redeclared preamble function
 * typedefs must not double-apply context attributes or bypass _Alignas,
 * _Thread_local, and initializer checks on function declarations.
 */
int g;

lock_fn_t my_lock;
void unlock(void) __attribute__((context(lock, 1, 0)));

void good_use(void)
{
	my_lock(1);
	unlock();
}

plain_fn_t bad_init = 0;
_Alignas(16) plain_fn_t bad_alignas;
_Thread_local plain_fn_t bad_tls;

/*
 * check-name: preamble-typedef-fn-wrapper-checks
 * check-command: sparse -std=gnu11 -Wcontext -Wno-decl -include preamble-typedef-fn-wrapper-checks.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
preamble-typedef-fn-wrapper-checks.inc:4:24: warning: non-ANSI function declaration of function 'lock_fn_t'
preamble-typedef-fn-wrapper-checks.c:17:12: warning: symbol with external linkage has initializer
preamble-typedef-fn-wrapper-checks.c:18:25: error: alignment specified for function 'bad_alignas'
preamble-typedef-fn-wrapper-checks.c:19:26: error: function 'bad_tls' cannot be thread-local
 * check-error-end
 */
