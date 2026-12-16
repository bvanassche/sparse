#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

static int f_mismatch(void)
{
	switch ((unsigned short)65535) {
	case -1:
		(void)((be32)1 + 1);
		return 1;
	}
	return 0;
}

static int f_match(void)
{
	switch ((unsigned short)65535) {
	case 65535:
		return 7;
	}
	return 0;
}

/*
 * check-name: linearize constant switch integer promotion
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$0
 * check-output-contains: ret\\.32 *\\$7
 */
