#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise __le32;

static void test_dead_decls(int x)
{
	switch (sizeof(int)) {
	case 4: {
		__le32 live_in_block = x;
		(void)live_in_block;
		break;
		__le32 dead_after_break = x;
		(void)dead_after_break;
	}
	case 2: {
		__le32 dead_in_block = x;
		(void)dead_in_block;
		break;
	}
	case 1:
		__le32 dead_c23_label = x;
		(void)dead_c23_label;
		break;
	}

	switch (sizeof(int)) {
		__le32 top_pre_case = 1;
	case 4:
		(void)(__force int)top_pre_case;
		break;
	}

	switch (sizeof(int))
	case 2: {
		__le32 braceless_dead = x;
		(void)braceless_dead;
	}
}

/*
 * check-name: dead declaration warning suppression in constant switch
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-switch-dead-decl.c:9:40: warning: incorrect type in initializer (different base types)
bitwise-switch-dead-decl.c:9:40:    expected restricted __le32 [usertype] live_in_block
bitwise-switch-dead-decl.c:9:40:    got int x
bitwise-switch-dead-decl.c:27:39: warning: incorrect type in initializer (different base types)
bitwise-switch-dead-decl.c:27:39:    expected restricted __le32 [usertype] top_pre_case
bitwise-switch-dead-decl.c:27:39:    got int
 * check-error-end
 */
