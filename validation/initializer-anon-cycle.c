/*
 * A brace-less initializer for a struct or union that (invalidly)
 * contains itself as an anonymous member must not make the
 * missing-braces descent of handle_list_initializer() loop forever.
 */
union U { union U; int x; };
union U u = { 1 };

struct A { struct A; int a; };
struct A a = { 1, 2 };

struct D;
struct C { struct D; int c; };
struct D { struct C; int d; };
struct C g = { 1, 2 };

/*
 * check-name: initializer-anon-cycle
 * check-command: sparse -Wno-decl $file
 * check-timeout: 1
 *
 * check-error-start
initializer-anon-cycle.c:6:18: error: unnamed field has incomplete type 'union U'
initializer-anon-cycle.c:9:20: error: unnamed field has incomplete type 'struct A'
initializer-anon-cycle.c:14:20: error: unnamed field has incomplete type 'struct C'
 * check-error-end
 */
