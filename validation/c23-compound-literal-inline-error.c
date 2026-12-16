static int top_sz = sizeof((inline int){ 1 });

static void f(void)
{
	(void)(inline int){ 1 };
	(void)(__inline int){ 1 };
	(void)(__inline__ int){ 1 };
	(void)(inline int[]){ 1, 2 };
	(void)(inline static int){ 1 };
	(void)(inline auto){ 1 };
}

/*
 * check-name: c23-compound-literal-inline-error
 * check-command: sparse -std=c23 -Wsparse-error -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
c23-compound-literal-inline-error.c:1:29: error: 'inline' is not allowed in compound literal
c23-compound-literal-inline-error.c:5:16: error: 'inline' is not allowed in compound literal
c23-compound-literal-inline-error.c:6:16: error: 'inline' is not allowed in compound literal
c23-compound-literal-inline-error.c:7:16: error: 'inline' is not allowed in compound literal
c23-compound-literal-inline-error.c:8:16: error: 'inline' is not allowed in compound literal
c23-compound-literal-inline-error.c:9:16: error: 'inline' is not allowed in compound literal
c23-compound-literal-inline-error.c:10:16: error: 'auto' is not allowed in compound literal
 * check-error-end
 */
