/*
 * A void declaration must also be reported if it is not the first
 * declarator of a declaration.
 */
void (*fp)(void), vv;
extern void (*efp)(void), evv;
typedef void (*fp_t)(void), v_t;

void f(void)
{
	void (*lfp)(void), lvv;
}

/*
 * check-name: void-decl-comma
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
void-decl-comma.c:5:21: error: void declaration
void-decl-comma.c:11:31: error: void declaration
 * check-error-end
 */
