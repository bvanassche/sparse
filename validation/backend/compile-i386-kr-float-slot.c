/*
 * Verify compile-i386 allocates an 8-byte stack slot (promoted double) for
 * K&R float parameters while leaving prototyped float parameters at 4 bytes.
 */
typedef float myfloat;

struct big {
	int a, b, c, d;
};

int kr_after_float(f, x, y)
	float f;
	int x;
	int y;
{
	return x + y;
}

int kr_proto_f(double, int, int);
int kr_proto_f(f, x, y)
	myfloat f;
	int x;
	int y;
{
	return x + y;
}

int kr_f(f, b, x)
	float f;
	_Bool b;
	int x;
{
	return (b ? 0x400 : 0) + x + 1;
}

int kr_2f(f1, f2, x, y)
	float f1;
	float f2;
	int x;
	int y;
{
	return x + y;
}

int kr_ll_f(ll, f, x, y)
	long long ll;
	float f;
	int x;
	int y;
{
	return x + y;
}

struct big kr_sret_f(f, x, y)
	float f;
	int x;
	int y;
{
	struct big r;

	r.a = x;
	r.b = y;
	r.c = x + y;
	r.d = x - y;
	return r;
}

int proto_after_float(float f, int x, int y)
{
	return x + y;
}

/*
 * check-name: compile-i386-kr-float-slot
 * check-command: compile --arch=i386 -std=gnu17 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-pattern(2): movl[[:space:]]*16(%esp), %eax
 * check-output-pattern(2): movl[[:space:]]*20(%esp), %edx
 * check-output-pattern(3): mov[a-z]*[[:space:]]*24(%esp), %eax
 * check-output-pattern(2): movl[[:space:]]*28(%esp), %eax
 * check-output-pattern(2): movl[[:space:]]*28(%esp), %edx
 * check-output-contains: movl[[:space:]]*72(%esp), %ecx
 * check-output-contains: movl[[:space:]]*76(%esp), %ecx
 * check-output-pattern(1): movl[[:space:]]*12(%esp), %eax
 * check-output-pattern(1): movl[[:space:]]*16(%esp), %edx
 */
