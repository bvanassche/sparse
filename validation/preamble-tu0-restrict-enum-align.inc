enum E : unsigned short;
typedef enum E __attribute__((bitwise)) bw_e;
typedef unsigned short __attribute__((bitwise)) bw_other;

bw_e g_bw;

void take_bw(bw_e x)
{
	(void)x;
}
