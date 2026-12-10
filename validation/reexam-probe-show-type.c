/*
 * show-parse.c:do_show_type() must probe-clone non-literal SYM_ARRAY->array_size
 * expressions before calling get_expression_value_silent() so formatting a type
 * during a diagnostic never mutates live array sizes or VLA initializers before
 * forward-declared tags complete.
 */
int read_p(void *p);

int test_ptr_sub_blows_arr(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 v; };
	char a[sizeof(struct box1) + 1];
	enum { N = sizeof((&a + 1) - &a) };
	(void)N;
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(sizeof(a) == 33, "sizeof(a) must be 33");
	return (int)sizeof(a);
}

int test_vla_show_type_offset(int n)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 v; };
	char a[({
		auto b = (struct box2){ .pad = 1, .v = (enum e2)2 };
		read_p(&b);
		n + b.v;
	})];
	enum { N = sizeof(({ int *p = &a; (void)p; 1; })) };
	(void)N;
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	return (int)sizeof(a);
}

void test_show_typename_reentrant(int n)
{
	typedef int arr_t[n + ({ long double *a = (unsigned long long *)0; (void)a; 1; })];
	(void)sizeof(({
		double *q = (arr_t *)0;
		q;
	}));
}

/*
 * check-name: reexam-probe-show-type
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla -Wptr-subtraction-blows $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$33$
 * check-output-contains: store\\.8 *\\$2 -> 16\\[
 * check-output-excludes: ret\\.32 *\\$3$
 * check-output-excludes: store\\.8 *\\$2 -> 1\\[
 *
 * check-error-start
reexam-probe-show-type.c:14:36: warning: potentially expensive pointer subtraction
reexam-probe-show-type.c:14:36:     'char [3]' has a non-power-of-2 size: 3
reexam-probe-show-type.c:30:40: warning: incorrect type in initializer (different base types)
reexam-probe-show-type.c:30:40:    expected int *p
reexam-probe-show-type.c:30:40:    got char ( * )[0]
reexam-probe-show-type.c:38:52: warning: incorrect type in initializer (different base types)
reexam-probe-show-type.c:38:52:    expected long double *a
reexam-probe-show-type.c:38:52:    got unsigned long long *
reexam-probe-show-type.c:40:30: warning: incorrect type in initializer (different base types)
reexam-probe-show-type.c:40:30:    expected double *q
reexam-probe-show-type.c:40:30:    got int [usertype] ( * )[0]
 * check-error-end
 */
