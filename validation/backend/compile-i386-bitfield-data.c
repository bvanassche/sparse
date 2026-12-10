/*
 * Emit the packed bytes of bit-field members of static structure and union
 * objects instead of zeroes, as 'gcc -m32' does: signed members, members
 * that span bytes or storage units, packed structures, overriding
 * designators, unions, nested structures, arrays of structures and
 * function-local static structures.
 */
struct b {
	unsigned a:3, b:5;
	int c:7;
};

struct sp {
	unsigned a:30;
	unsigned b:6;
	long long c:40;
	unsigned char d:3;
};

struct __attribute__((packed)) pk {
	unsigned char x;
	unsigned a:20;
	unsigned b:9;
};

struct o {
	char c;
	struct b in;
	struct b arr[2];
};

union u {
	struct {
		unsigned a:3, b:5;
	} s;
	unsigned char c;
};

struct b g = { 5, 17, -3 };
struct sp gsp = { 0x3fffffff, 33, -2, 5 };
struct pk gpk = { 1, 0xabcde, 0x155 };
struct o gn = { 1, { 1, 2, 3 }, { [1] = { .c = -1 } } };
struct b gd = { .b = 3, .a = 6, .b = 30 };
union u gu = { .c = 0xff, .s.b = 21 };
struct b ga[3] = { [0 ... 2] = { 7, 9, 11 }, [1].a = 2 };

int f(void)
{
	static struct b ls = { 4, 22, -50 };

	return ls.a;
}

/*
 * check-name: compile-i386-bitfield-data
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: not implemented
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*141$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*125$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*161$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*222$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*188$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*90$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*21$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*17$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*127$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*246$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*168$
 * check-output-pattern(3): ^[[:space:]]*\\.byte[[:space:]]*11$
 * check-output-pattern(2): ^[[:space:]]*\\.byte[[:space:]]*79$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*74$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*180$
 * check-output-pattern(1): ^[[:space:]]*\\.byte[[:space:]]*78$
 *
 * check-error-start
backend/compile-i386-bitfield-data.c:43:18: warning: Initializer entry defined twice
backend/compile-i386-bitfield-data.c:43:34:   also defined here
backend/compile-i386-bitfield-data.c:44:17: warning: Initializer entry defined twice
backend/compile-i386-bitfield-data.c:44:28:   also defined here
 * check-error-end
 */
