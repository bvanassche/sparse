/*
 * Ordered comparisons and GNU switch case ranges on ICE fouled expressions
 * produced from unsigned sub-int bitwise operands via |, ^, ?:, and & with ~0
 * are byte-order-independent and must not emit false-positive -Wbitwise
 * warnings, while direct forced fouled casts still warn.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned short __bitwise be16;

int test_fouled_ice_order(void)
{
	int r = 0;

	r += ((~((__force be16)0x0080)) | 0) < 0;
	r += (((__force be16)0x0080) ^ ~0) < 0;
	r += (1 ? ((__force be16)0x0080) : ~0) < 0;
	r += (0 ? ((__force be16)0x0080) : ~0) < 0;
	r += ((~((__force be16)0x0080)) & ~0) < 0;
	switch (((__force be16)0x0080) ^ ~0) {
	case -1 ... 0:
		r++;
		break;
	}
	/* Direct forced fouled cast is not from unsigned restricted ops. */
	r += ((__force typeof(~((be16)0)))0x80000000) < 0;
	return r;
}

/*
 * check-name: bitwise-fouled-ice-order
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-ice-order.c:27:16: warning: restricted be16 degrades to integer
 * check-error-end
 */
