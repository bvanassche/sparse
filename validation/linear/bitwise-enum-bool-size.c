/*
 * A bitwise enum with fixed underlying type bool must use 8-bit storage width
 * in examine_enum_type() and Sparse IR, matching non-bitwise enum : bool.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum __bitwise tag_bw_b : bool {
	BW_F = 0,
	BW_T = 1,
};

enum tag_bw_b load_bw_b(enum tag_bw_b *p)
{
	return *p;
}

enum tag_bw_b fcast_bw_b(unsigned char c)
{
	return (__force enum tag_bw_b)c;
}

/*
 * check-name: bitwise-enum-bool-size
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load\.8
 * check-output-contains: setne\.8
 * check-output-pattern(2): ret\.8
 */
