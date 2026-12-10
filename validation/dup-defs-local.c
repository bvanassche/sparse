extern int a, *ptr;

int a = 0;
int a = 1;

int *ptr = &a;
int *ptr = &a;

static void foo(void)
{
	int a = 0;
	int a = 1;

	int *ptr = &a;
	int *ptr = &a;
}

/*
 * check-name: duplicated-defs
 *
 * check-error-start
dup-defs-local.c:4:5: error: symbol 'a' has multiple initializers (originally initialized at dup-defs-local.c:3)
dup-defs-local.c:7:5: error: symbol 'ptr' has multiple initializers (originally initialized at dup-defs-local.c:6)
dup-defs-local.c:12:13: error: symbol 'a' has multiple initializers (originally initialized at dup-defs-local.c:11)
dup-defs-local.c:15:13: error: symbol 'ptr' has multiple initializers (originally initialized at dup-defs-local.c:14)
 * check-error-end
 */
