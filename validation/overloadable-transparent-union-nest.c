#define OV __attribute__((overloadable))
#define TU __attribute__((transparent_union))

/* Invalid, but must not recurse forever. */
union cyc { union cyc self; int x; } TU;
void fc(union cyc a) OV;
void fc(double a) OV;

union u0 { int a; unsigned b; } TU;
union u1 { union u0 a; union u0 b; } TU;
union u2 { union u1 a; union u1 b; } TU;
union u3 { union u2 a; union u2 b; } TU;
int fn(union u3 a) OV;
double fn(double a) OV;

static void test(void)
{
	fc(1);
	/* Only the outermost union is transparent. */
	_Static_assert(_Generic(fn(1), double: 1, default: 0), "nested");
}

/*
 * check-name: overloadable: nested and self-referential transparent unions
 * check-command: sparse -std=c11 -Wno-decl $file
 */
