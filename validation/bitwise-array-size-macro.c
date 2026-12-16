/*
 * Inside a macro expansion, outer VLA dimensions, inner constant bitwise
 * array dimensions, and sibling array types share the same source position.
 * finish_sizeof_vla_bitwise() must deduplicate only clones of handled_vla
 * rather than dropping distinct same-position array bounds.
 */
#define __force __attribute__((force))
typedef unsigned int __attribute__((bitwise)) bw_t;

#define M(n) sizeof(int[n][(__force bw_t)4])
#define M2(a, b) sizeof(int[a][b])
#define M_COMMA(n, m) sizeof(*((void)(int (*)[m])0, (int (*)[n])0))
#define M_TERN(n, m) sizeof(*(1 ? (int (*)[n])0 : (int (*)[m])0))

unsigned long f(int n, bw_t m)
{
	return M(n) + M2(n, (__force bw_t)4) +
	       M_COMMA(n, (__force bw_t)4) + M_COMMA(n, m) +
	       M_TERN(n, (__force bw_t)4) + M_TERN(n, m);
}

/*
 * check-name: bitwise-array-size-macro
 * check-command: sparse -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-array-size-macro.c:17:16: warning: Variable length array is used.
bitwise-array-size-macro.c:17:16: warning: restricted bw_t degrades to integer
bitwise-array-size-macro.c:17:23: warning: Variable length array is used.
bitwise-array-size-macro.c:17:23: warning: restricted bw_t degrades to integer
bitwise-array-size-macro.c:18:16: warning: Variable length array is used.
bitwise-array-size-macro.c:18:16: warning: restricted bw_t degrades to integer
bitwise-array-size-macro.c:18:46: warning: Variable length array is used.
bitwise-array-size-macro.c:18:46: warning: Variable length array is used.
bitwise-array-size-macro.c:18:46: warning: restricted bw_t degrades to integer
bitwise-array-size-macro.c:19:16: warning: Variable length array is used.
bitwise-array-size-macro.c:19:16: warning: restricted bw_t degrades to integer
bitwise-array-size-macro.c:19:45: warning: Variable length array is used.
bitwise-array-size-macro.c:19:45: warning: Variable length array is used.
bitwise-array-size-macro.c:19:45: warning: restricted bw_t degrades to integer
 * check-error-end
 */
