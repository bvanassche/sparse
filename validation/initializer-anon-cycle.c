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
 * check-timeout:
 *
 * check-error-start
initializer-anon-cycle.c:7:15: warning: bogus initializer for self-containing union U
initializer-anon-cycle.c:10:16: warning: bogus initializer for self-containing struct A
initializer-anon-cycle.c:15:16: warning: missing braces around initializer
initializer-anon-cycle.c:15:16: warning: bogus initializer for self-containing struct C
 * check-error-end
 */
