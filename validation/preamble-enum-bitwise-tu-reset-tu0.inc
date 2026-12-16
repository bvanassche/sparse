enum __attribute__((bitwise)) E_pre;
enum E_post __attribute__((bitwise));

enum __attribute__((bitwise)) E_bw;
pre_bw_e tu0_unify(enum E_bw x)
{
	return x;
}

enum __attribute__((aligned(16))) E_al : unsigned char;
enum __attribute__((noderef)) E_nd : int;
