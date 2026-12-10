void f1(int n, struct S1 { char buf[n]; } a);
struct S1 {
	int y;
};

void f2(int n, enum E1 { V = sizeof(n) } e);
int bad = V;

void f_def(int n, struct S2 { char buf[n]; } a)
{
	struct S2 b = a;
	(void)b;
}

/*
 * check-name: prototype-scope-tags
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
prototype-scope-tags.c:7:11: error: undefined identifier 'V'
prototype-scope-tags.c:9:40: warning: Variable length array is used.
 * check-error-end
 */
