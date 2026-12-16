/*
 * fouled_expr_from_unsigned_restrict() must unwrap SYM_ENUM alongside
 * SYM_NODE so byte-order-independent fouled ICE comparisons on unsigned
 * enum __bitwise do not emit spurious -Wbitwise degradation warnings.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum __bitwise e16 : unsigned short {
	E16_0 = 0,
};

int test(void)
{
	return (~((__force enum e16)0x0080) < 0) +
	       (~((__force enum e16)0x0080) <= 0) +
	       (~((__force enum e16)0x0080) > 0) +
	       (~((__force enum e16)0x0080) >= 0);
}

/*
 * check-name: bitwise-enum-fouled-ice-order
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
