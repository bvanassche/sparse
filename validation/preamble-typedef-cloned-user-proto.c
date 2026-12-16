/*
 * TU1 declarations using a cloned TU-dependent preamble function typedef must
 * attach to the typedef's user list via ctx.td_base so redeclaring the
 * typedef with a prototype in TU1 propagates to direct functions, pointers,
 * and derived typedef aliases.
 */
extern fn_t g;
extern fn_t *gp;
typedef fn_t fn_alias_t;
extern fn_alias_t g2;

typedef ret_t fn_t(int);

void call_all(void)
{
	(void)g(1);
	(void)gp(1);
	(void)g2(1);
}

/*
 * check-name: preamble-typedef-cloned-user-proto
 * check-command: sparse -std=gnu17 -Wno-decl -include preamble-typedef-cloned-user-proto.inc $file
 */
