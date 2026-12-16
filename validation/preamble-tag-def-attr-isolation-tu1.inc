struct S {
	int a;
} __attribute__((designated_init));

enum __attribute__((aligned(16))) E : unsigned char {
	E_A = 1,
};

void tu1_call(int *p)
{
	call_s(p);
	call_e(p);
}
