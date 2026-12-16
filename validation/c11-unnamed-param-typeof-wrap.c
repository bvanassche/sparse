void f_ptr_wrap(typeof(int) *) {}
void f_void_ok(typeof(void)) {}
void f_direct(typeof(int)) {}

/*
 * check-name: c11-unnamed-param-typeof-wrap
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
c11-unnamed-param-typeof-wrap.c:1:17: error: omitting parameter name in function definition is a C23 feature
c11-unnamed-param-typeof-wrap.c:3:15: error: omitting parameter name in function definition is a C23 feature
 * check-error-end
 */
