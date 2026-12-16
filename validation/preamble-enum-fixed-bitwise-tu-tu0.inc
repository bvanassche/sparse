enum __attribute__((bitwise)) E_pre;
enum E_post __attribute__((bitwise));

void tu0_use(void)
{
	enum E_pre x = 1;
	enum E_post y = 1;

	(void)x;
	(void)y;
}
