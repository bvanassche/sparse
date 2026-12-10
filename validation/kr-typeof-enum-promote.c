/*
 * Deferred-typeof K&R parameters of an enumeration type narrower than 'int'
 * must be promoted to 'int' for function type compatibility, before and
 * after the K&R definition, like other narrow integer K&R parameters.
 */
enum __attribute__((packed)) pe { PE0 = 0, PE1 = 1 };
enum pe ev;

void g_ok(int);
void g_ok(x) typeof(ev) x; { (void)x; }
void g_bad(enum pe);
void g_bad(x) typeof(ev) x; { (void)x; }

void g_after_ok(x) typeof(ev) x; { (void)x; }
void g_after_ok(int);
void g_after_bad(x) typeof(ev) x; { (void)x; }
void g_after_bad(enum pe);

/*
 * check-name: kr-typeof-enum-promote
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-typeof-enum-promote.c:12:6: error: symbol 'g_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-typeof-enum-promote.c:12:6:    void extern [addressable] [toplevel] g_bad( ... )
kr-typeof-enum-promote.c:11:6: note: previously declared as:
kr-typeof-enum-promote.c:11:6:    void extern [addressable] [toplevel] g_bad( ... )
kr-typeof-enum-promote.c:17:6: error: symbol 'g_after_bad' redeclared with different type (incompatible argument 1 (different type sizes)):
kr-typeof-enum-promote.c:17:6:    void extern [addressable] [toplevel] g_after_bad( ... )
kr-typeof-enum-promote.c:16:6: note: previously declared as:
kr-typeof-enum-promote.c:16:6:    void extern [addressable] [toplevel] g_after_bad( ... )
 * check-error-end
 */
