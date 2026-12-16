static void f(void)
{
	(void)(auto *){ nullptr };
	(void)(auto []){ 1, 2 };
	(void)(constexpr auto *){ nullptr };
	(void)(auto (*)(void)){ nullptr };
	(void)(__auto_type *){ nullptr };
	(void)sizeof((auto *){ nullptr });
	(void)sizeof(auto (*)(void));
}

/*
 * check-name: c23-compound-literal-auto-error
 * check-command: sparse -std=c23 -Wsparse-error -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
c23-compound-literal-auto-error.c:3:16: error: 'auto' is not allowed in compound literal
c23-compound-literal-auto-error.c:4:16: error: 'auto' is not allowed in compound literal
c23-compound-literal-auto-error.c:5:16: error: 'auto' is not allowed in compound literal
c23-compound-literal-auto-error.c:6:16: error: 'auto' is not allowed in compound literal
c23-compound-literal-auto-error.c:7:16: error: '__auto_type' is not allowed in compound literal
c23-compound-literal-auto-error.c:8:23: error: 'auto' is not allowed in compound literal
c23-compound-literal-auto-error.c:9:22: error: 'auto' in type name
c23-compound-literal-auto-error.c:9:15: error: cannot size expression
 * check-error-end
 */
