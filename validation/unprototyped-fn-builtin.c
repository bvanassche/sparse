/*
 * Comparing a function pointer (prototyped or unprototyped) against a
 * polymorphic builtin whose return type is NULL must not dereference NULL
 * in type_difference().
 */
int (*p0)(const volatile void *, int) = __atomic_load_n;
int (*p1)() = __atomic_load_n;
int (*p2)() = __atomic_add_fetch;

/*
 * check-name: unprototyped-fn-builtin
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
unprototyped-fn-builtin.c:6:41: error: taking the address of built-in function '__atomic_load_n'
unprototyped-fn-builtin.c:7:15: error: taking the address of built-in function '__atomic_load_n'
unprototyped-fn-builtin.c:8:15: error: taking the address of built-in function '__atomic_add_fetch'
 * check-error-end
 */
