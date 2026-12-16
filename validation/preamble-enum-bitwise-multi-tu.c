typedef enum __attribute__((bitwise)) gnu_e bw_g;
enum gnu_e { G_0 = 0 };

typedef enum __attribute__((bitwise)) shared_e bw_s;

enum E_pre { EP_0 = 0 };

void test_tu1(void)
{
	bw_g g = 0;
	enum shared_e s = 1;
	bw_s bs = 0;
	enum E_pre x = 1;

	g = 1;
	bs = 1;
	(void)g;
	(void)s;
	(void)bs;
	(void)x;
}

/*
 * check-name: preamble-enum-bitwise-multi-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-enum-bitwise-multi-tu.inc ./preamble-enum-bitwise-multi-tu-tu0.inc $file
 *
 * check-error-start
preamble-enum-bitwise-multi-tu.c:15:11: warning: incorrect type in assignment (different base types)
preamble-enum-bitwise-multi-tu.c:15:11:    expected restricted bw_g [usertype] g
preamble-enum-bitwise-multi-tu.c:15:11:    got int
preamble-enum-bitwise-multi-tu.c:16:12: warning: incorrect type in assignment (different base types)
preamble-enum-bitwise-multi-tu.c:16:12:    expected restricted shared_e [usertype] bs
preamble-enum-bitwise-multi-tu.c:16:12:    got int
 * check-error-end
 */
