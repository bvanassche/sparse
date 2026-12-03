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

/* An object of type typeof((void *)0) is not a null pointer constant. */
long typeof_null_to_long(struct s *p);
long typeof_null_to_long(struct s *p)
{
	typeof((void *)0) a = p;
	long l = a;

	return l;
}

/*
 * check-name: typeof-null
 *
 * check-error-start
typeof-null.c:41:18: warning: incorrect type in initializer (different base types)
typeof-null.c:41:18:    expected long l
typeof-null.c:41:18:    got void *a
 * check-error-end
 */
