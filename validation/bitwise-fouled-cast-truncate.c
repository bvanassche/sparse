/*
 * Bitwise complement '~' on a narrow (<32-bit) restricted constant yields
 * a 32-bit int-promoted SYM_FOULED value whose upper bits are 1s. Implicitly
 * or explicitly unfouling that value back to its narrow restricted type must
 * not trigger false-positive -Wcast-truncate warnings, while genuine
 * truncations must still warn.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned short __bitwise __le16;
typedef unsigned short __bitwise __be16;
typedef unsigned char __bitwise __u8_bw;

static void ok_unfouled_masks(__le16 *p, __be16 *q, __u8_bw *r, __be16 v)
{
	*p &= ~((__force __le16)0x8000);
	*p &= ~((__force __le16)0x00ff);
	*p = (*p & ~((__force __le16)0xffff)) | ((__force __le16)0x0001);
	*p = *p & ~((__force __le16)0xff00);
	*p |= ~((__force __le16)0x8000);
	*p ^= ~((__force __le16)0x8000);
	*q = (*q & ~((__force __be16)0x00c0)) | v;
	*q = *q & ~((__force __be16)0xff3f);
	*r &= ~((__force __u8_bw)0x80);
	*r = *r & ~((__force __u8_bw)0xff);
	*p = (__force __le16)~((__force __le16)0x8000);
}

static void warn_real_truncations(__le16 *p, unsigned short *q,
				  unsigned char *b)
{
	*b = (__force unsigned char)~((__force __le16)0x0080);
	*p = (__force __le16)0xffff7fffU;
	*q = (unsigned short)~((unsigned short)0x8000);
}

/*
 * check-name: bitwise-fouled-cast-truncate
 * check-command: sparse -Wbitwise -Wcast-truncate -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-cast-truncate.c:33:37: warning: cast truncates bits from constant value (ffffff7f becomes 7f)
bitwise-fouled-cast-truncate.c:34:30: warning: cast truncates bits from constant value (ffff7fff becomes 7fff)
bitwise-fouled-cast-truncate.c:35:30: warning: cast truncates bits from constant value (ffff7fff becomes 7fff)
 * check-error-end
 */
