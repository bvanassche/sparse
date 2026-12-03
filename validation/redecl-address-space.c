/*
 * The address space of an object is a property of the object. A
 * redeclaration that does not specify an address space, e.g. the
 * 'extern typeof(x) x;' declaration of the Linux kernel EXPORT_SYMBOL()
 * macro, refers to the same object and must not drop its address space.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))

struct ct {
	int state;
};

struct ct __percpu ct_var = { 1 };
extern typeof(ct_var) ct_var;

void use(struct ct __percpu *p);
void use_plain(struct ct *p);

void f(void);
void f(void)
{
	use(&ct_var);
	use_plain(&ct_var);
}

/*
 * check-name: redecl-address-space
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
redecl-address-space.c:23:20: warning: incorrect type in argument 1 (different address spaces)
redecl-address-space.c:23:20:    expected struct ct *p
redecl-address-space.c:23:20:    got struct ct [noderef] __percpu *
 * check-error-end
 */
