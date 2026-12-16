enum __attribute__((noderef)) E : int;
int (*fp2)(enum E *) = deref_e;

enum __attribute__((address_space(1))) E_as : int;
void check_as(enum E_as *p)
{
	int *q = (int *)p;

	(void)q;
}
