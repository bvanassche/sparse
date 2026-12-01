void amb(int) __attribute__((overloadable));
void amb(double) __attribute__((overloadable));
void pos_only(const void *p __attribute__((pass_object_size(0))));

enum ef : short { EF_A = 0 };
int ep_fixed(short *) __attribute__((overloadable));
double ep_fixed(void *) __attribute__((overloadable));

static void test_c23(enum ef *pef)
{
	static_assert(sizeof(ep_fixed(pef)) == sizeof(int));
	typeof(nullptr) np1 = amb;
	typeof(nullptr) np2 = pos_only;
	(void)np1;
	(void)np2;
}

/*
 * check-name: overloadable-c23-nullptr-reject
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
overloadable-c23-nullptr-reject.c:12:31: error: address of overloaded function 'amb' is ambiguous
overloadable-c23-nullptr-reject.c:2:6: candidate function
overloadable-c23-nullptr-reject.c:1:6: candidate function
overloadable-c23-nullptr-reject.c:13:31: error: cannot take address of function 'pos_only' with pass_object_size attribute
 * check-error-end
 */
