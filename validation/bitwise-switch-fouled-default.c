#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;
typedef unsigned int __bitwise be32;

static void test(be16 a16, be32 a32)
{
	switch (~a16) {
	default:
		break;
	}
	switch (~a16) {
	}
	/* Unfouled default-only or empty switch stays silent */
	switch (a32) {
	default:
		break;
	}
	switch (a16) {
	default:
		break;
	}
}

/*
 * check-name: bitwise-switch-fouled-default
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-switch-fouled-default.c:11:9: warning: switch with no cases
bitwise-switch-fouled-default.c:7:17: warning: restricted be16 degrades to integer
bitwise-switch-fouled-default.c:11:17: warning: restricted be16 degrades to integer
 * check-error-end
 */
