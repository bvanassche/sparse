#define __noderef __attribute__((noderef))

typedef int tgt_t;

static typeof(tgt_t) __noderef *(*(*multi_ret_fn(void))(int))[2];

static void test_multi_typeof(void)
{
	int (*(*fp)(int))[2] = (void *)0;

	(void)fp;
	fp = multi_ret_fn();
}

/*
 * check-name: function-attribute-ret-fnptr-multi-typeof
 * check-command: sparse -Wbitwise -Wno-decl $file
 *
 * check-error-start
function-attribute-ret-fnptr-multi-typeof.c:12:12: warning: incorrect type in assignment (different base types)
function-attribute-ret-fnptr-multi-typeof.c:12:12:    expected int ( *( *fp )( ... ) )[2]
function-attribute-ret-fnptr-multi-typeof.c:12:12:    got int [noderef] [usertype] *( *( * )( ... ) )[2]
 * check-error-end
 */
