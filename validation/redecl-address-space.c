/*
 * The address space of an object is a property of the object. A
 * redeclaration that does not specify an address space, e.g. the
 * 'extern typeof(x) x;' declaration of the Linux kernel EXPORT_SYMBOL()
 * macro, refers to the same object and must not drop its address space.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))
#define __noderef __attribute__((noderef))
#define __safe __attribute__((safe))

struct ct {
	int state;
};

struct ct __percpu ct_var = { 1 };
extern typeof(ct_var) ct_var;

int __noderef nd_var;
extern typeof(nd_var) nd_var;

int * __safe p_safe;
extern typeof(p_safe) p_safe;

int * __safe __percpu p_as_safe;
extern typeof(p_as_safe) p_as_safe;

extern int __percpu comma_x;
extern typeof(comma_x) comma_y, comma_x;

extern int __percpu comma_def_x;
typeof(comma_def_x) comma_def_y, comma_def_x;

extern int __percpu comma_dup;
extern typeof(comma_dup) comma_dup, comma_dup;

extern int __percpu comma_arr[4];
extern typeof((comma_arr)) comma_arr_y, comma_arr;

extern int __percpu nested_gx;

typedef int myint_t;
extern myint_t __percpu td_orig_x;
extern typeof(td_orig_x) td_orig_y, td_orig_x;

void use(struct ct __percpu *p);
void use_int(int __percpu *p);
void use_plain(struct ct *p);
void use_int_plain(int *p);
void use_ptr_plain(int **p);

void f(void);
void f(void)
{
	use(&ct_var);
	use_plain(&ct_var);
	use_int_plain(&nd_var);
	if (p_safe)
		use_plain((void *)0);
	if (p_as_safe)
		use_ptr_plain(&p_as_safe);
	(void)&comma_y;
	use_int(&comma_x);
	(void)&comma_def_y;
	use_int(&comma_def_x);
	use_int(&comma_dup);
	(void)&comma_arr_y;
	use_int(comma_arr);
	(void)&td_orig_y;
	use_int(&td_orig_x);
	{
		extern typeof(nested_gx) nested_gx;
		{
			extern typeof(nested_gx) nested_gx;

			use_int(&nested_gx);
		}
	}
}

/*
 * check-name: redecl-address-space
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
redecl-address-space.c:55:20: warning: incorrect type in argument 1 (different address spaces)
redecl-address-space.c:55:20:    expected struct ct *p
redecl-address-space.c:55:20:    got struct ct [noderef] __percpu *
redecl-address-space.c:56:24: warning: incorrect type in argument 1 (different modifiers)
redecl-address-space.c:56:24:    expected int *p
redecl-address-space.c:56:24:    got int [noderef] *
redecl-address-space.c:57:13: warning: testing a 'safe expression'
redecl-address-space.c:59:13: warning: testing a 'safe expression'
redecl-address-space.c:60:32: warning: incorrect type in argument 1 (different address spaces)
redecl-address-space.c:60:32:    expected int **p
redecl-address-space.c:60:32:    got int *[noderef] __percpu *
redecl-address-space.c:59:13: warning: dereference of noderef expression
 * check-error-end
 */
