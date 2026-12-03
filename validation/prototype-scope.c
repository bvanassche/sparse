/*
 * A parameter is in scope in the declaration of the parameters that follow
 * it in the same parameter list.
 */
static int add(int a, typeof(a) b)
{
	return a + b;
}

static char first(int n, char buf[n])
{
	return buf[0];
}

/* A parameter hides a symbol with the same name at file scope. */
static struct hidden { int x; } len;

static int hides(int len, typeof(len) b)
{
	return len + b;
}

/* A nested function declarator can refer to the outer parameters. */
static int nested(int n, int (*fn)(int m, typeof(n) x))
{
	return fn(n, n);
}

int use(char *p);
int use(char *p)
{
	return add(1, 2) + first(1, p) + hides(3, 4) + nested(5, (void *)0);
}

/* The scope of a parameter ends at the end of the function declarator. */
void proto(int only_in_prototype);
int after = only_in_prototype;

/*
 * check-name: prototype-scope
 *
 * check-error-start
prototype-scope.c:10:35: warning: Variable length array is used.
prototype-scope.c:37:13: error: undefined identifier 'only_in_prototype'
 * check-error-end
 */
