typedef unsigned short __attribute__((bitwise)) u16b;
extern u16b a;
extern typeof(~a) x;

/*
 * check-name: ctags-fouled-typeof
 * check-command: ctags -Wno-decl $file && cat tags && rm -f tags
 *
 * check-output-ignore
 * check-output-contains: ^a[[:space:]]ctags-fouled-typeof\.c[[:space:]]
 * check-output-contains: ^u16b[[:space:]]ctags-fouled-typeof\.c[[:space:]].*t[[:space:]]
 * check-output-contains: ^x[[:space:]]ctags-fouled-typeof\.c[[:space:]]
 */
