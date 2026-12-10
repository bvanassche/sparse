/*
 * The type of '(void *)0' is 'void *'. Objects declared with
 * typeof((void *)0) or with __auto_type and a '(void *)0' initializer
 * must accept any object pointer. This is e.g. what the Linux kernel
 * rcu_replace_pointer(p, NULL, c) macro relies on.
 */
struct s;

void *typeof_null(struct s *p);
void *typeof_null(struct s *p)
{
	typeof((void *)0) a = p;
	typeof((void *)0) b;

	b = p;
	return a ? a : b;
}

void *typeof_unqual_null(struct s *p);
void *typeof_unqual_null(struct s *p)
{
	typeof_unqual((void *)0) a = p;

	return a;
}

void *auto_type_null(struct s *p);
void *auto_type_null(struct s *p)
{
	__auto_type a = (void *)0;

	a = p;
	return a;
}

/*
 * An object of type typeof((void *)0) is not a null pointer constant. Hence,
 * it cannot be assigned to a pointer to another address space and it does
 * not take the type of the other operand of a conditional expression.
 */
#define __user __attribute__((noderef, address_space(__user)))

int __user *typeof_null_to_user(void);
int __user *typeof_null_to_user(void)
{
	typeof((void *)0) a = (void *)0;
	int __user *u = a;

	return u;
}

int typeof_null_conditional(int *ip);
int typeof_null_conditional(int *ip)
{
	typeof((void *)0) a = (void *)0;

	return sizeof(*(1 ? a : ip));
}

/*
 * check-name: typeof-null
 * check-command: sparse -Wpointer-arith $file
 *
 * check-error-start
typeof-null.c:47:25: warning: incorrect type in initializer (different address spaces)
typeof-null.c:47:25:    expected int [noderef] __user *u
typeof-null.c:47:25:    got void *a
typeof-null.c:57:16: warning: expression using sizeof(void)
 * check-error-end
 */
