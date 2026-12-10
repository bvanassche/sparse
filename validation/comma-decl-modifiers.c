/*
 * Declarations after a comma must check implicit types, function types in
 * declarations with missing specifiers, and __auto_type declarator rules just
 * like the first declarator.
 */
static a, b;
static c, f(void);

void fn(void)
{
	__auto_type x = 1, g(void);
}

/*
 * check-name: comma-decl-modifiers
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
comma-decl-modifiers.c:6:8: warning: 'a' has implicit type
comma-decl-modifiers.c:6:11: warning: 'b' has implicit type
comma-decl-modifiers.c:7:8: warning: 'c' has implicit type
comma-decl-modifiers.c:7:11: warning: 'f()' has implicit return type
comma-decl-modifiers.c:11:21: error: __auto_type on declaration list
comma-decl-modifiers.c:11:28: error: 'g()' has __auto_type return type
comma-decl-modifiers.c:11:28: error: __auto_type on non-identifier
 * check-error-end
 */
