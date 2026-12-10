/*
 * Emit the bit patterns of floating-point objects with static storage
 * duration and of floating-point array, structure and union members
 * instead of silently not emitting them or emitting zeroes. Use the x87
 * extended precision format for long double, padded to its size.
 */
struct p {
	int i;
	double d;
	float f;
	long double l;
};

union fu {
	float f;
	int i;
};

double gd = 1.5;
float gf = 2.0f;
long double gl;
long double gl2 = -3.25L;
static double sd = -0.0;
float fa[3] = { 1.0f, 0.1 };
double di = 1;
float fi = -7;
struct p ps = { 301, 2.5, -1.0f, 0.5L };
union fu gfu = { 1.75f };
double *pd = &gd;
double *pcl = &(double){ 6.25 };
long double la[2] = { [1] = 1e100L };
double dz = 1.0 / 0.0;

double *f(void)
{
	static double ls = 9.5;

	return &ls;
}

float *g(void)
{
	static float lfa[2] = { 3.5f };

	return lfa;
}

/*
 * check-name: compile-i386-float-data
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^gd:$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*gd, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x3ff8000000000000$
 * check-output-contains: ^gf:$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x40000000$
 * check-output-pattern(1): ^[[:space:]]*\\.comm[[:space:]]*gl,12,4$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*gl2, 12$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xd000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0xc000$
 * check-output-contains: ^sd:$
 * check-output-excludes: ^\\.globl sd$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*fa, 12$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x3f800000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x3dcccccd$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x3ff0000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0xc0e00000$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*ps, 28$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*301$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4004000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0xbf800000$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0x8000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0x3ffe$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x3fe00000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*gd$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4019000000000000$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*la, 24$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*12$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x924d692ca61be758$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0x414b$
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*dz, 8$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4023000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x40600000$
 *
 * check-error-start
backend/compile-i386-float-data.c:32:17: warning: division by zero
backend/compile-i386-float-data.c:32:17: warning: unsupported floating-point initializer
 * check-error-end
 */
