#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

static inline void mix_dead(be32 x, int plain)
{
	x = plain;
	(void)x;
}

static inline void mix_live(be32 x, int plain)
{
	x = plain;
	(void)x;
}

void dead_switch_inline(void)
{
	switch (0) {
	case 1:
		mix_dead(0, 1);
	}
	switch (1) {
	case 1:
		mix_live(0, 1);
	}
}

/*
 * check-name: dead-switch-inline-bitwise-warn
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
expand/dead-switch-inline-bitwise-warn.c:12:11: warning: incorrect type in assignment (different base types)
expand/dead-switch-inline-bitwise-warn.c:12:11:    expected restricted be32 [usertype] x
expand/dead-switch-inline-bitwise-warn.c:12:11:    got int plain
 * check-error-end
 */
