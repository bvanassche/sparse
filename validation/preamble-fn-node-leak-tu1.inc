enum __attribute__((noderef, address_space(1), aligned(16))) E : int;

void tu1_call(void)
{
	(void)f_ret();
	(void)f_typeof();
}
