#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

static void test(int c, void (*fp1)(), void (*fp2)(be32),
		 void (*(*np1)(int))(), void (*(*np2)(int))(be32),
		 be32 (*(*rp1)(int))(), unsigned int (*(*rp2)(int))())
{
	void (*ok1)(be32) = c ? fp1 : fp2;
	void (*(*nok1)(int))(be32) = c ? np1 : np2;
	void (*bad1)(int) = c ? fp1 : fp2;
	void (*bad2)(int) = c ? fp2 : fp1;
	void (*(*nbad1)(int))(int) = c ? np1 : np2;
	void (*(*nbad2)(int))(int) = c ? np2 : np1;

	/* Incompatible pointee return/param types remain errors */
	(void)(c ? rp1 : rp2);

	(void)ok1; (void)nok1;
	(void)bad1; (void)bad2; (void)nbad1; (void)nbad2;
}

/*
 * check-name: bitwise-cond-composite-proto
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-cond-composite-proto.c:10:31: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-cond-composite-proto.c:10:31:    expected void ( *bad1 )( ... )
bitwise-cond-composite-proto.c:10:31:    got void ( * )( ... )
bitwise-cond-composite-proto.c:11:31: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-cond-composite-proto.c:11:31:    expected void ( *bad2 )( ... )
bitwise-cond-composite-proto.c:11:31:    got void ( * )( ... )
bitwise-cond-composite-proto.c:12:40: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-cond-composite-proto.c:12:40:    expected void ( *( *nbad1 )( ... ) )( ... )
bitwise-cond-composite-proto.c:12:40:    got void ( *( * )( ... ) )( ... )
bitwise-cond-composite-proto.c:13:40: warning: incorrect type in initializer (incompatible argument 1 (different base types))
bitwise-cond-composite-proto.c:13:40:    expected void ( *( *nbad2 )( ... ) )( ... )
bitwise-cond-composite-proto.c:13:40:    got void ( *( * )( ... ) )( ... )
bitwise-cond-composite-proto.c:16:18: error: incompatible types in conditional expression (different base types):
bitwise-cond-composite-proto.c:16:18:    restricted be32 ( *( * )( ... ) )( ... )
bitwise-cond-composite-proto.c:16:18:    unsigned int ( *( * )( ... ) )( ... )
 * check-error-end
 */
