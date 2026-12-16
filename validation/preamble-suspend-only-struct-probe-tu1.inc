enum __attribute__((aligned(16))) E : unsigned char {
	E_A = 1,
};

_Static_assert(_Alignof(g_box) == 16, "tu1 g_box align 16");

void tu1_call(int *p)
{
	call_f(p);
}
