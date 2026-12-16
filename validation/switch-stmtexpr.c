static int bad_switch_case(int c)
{
	int y = 0;

	switch (c) {
	case 0:
		return 0;
	if (0)
		(void)({ case 1: 42; });
	y = ({ case 5: c = 42; 1; });
	({ case 6: c = 2; });
	default:
		return 1;
	}
	return y;
}

static int bad_switch_range_default(int c)
{
	int r = 0;

	switch (c) {
	({
	case 2 ... 4:
		r = 2;
	default:
		r = 3;
		0;
	});
	}
	return r;
}

static int valid_switch_in_stmtexpr(int c)
{
	return ({
		int r = 0;
		switch (c) {
		case 1:
			r = ({ 10; });
			break;
		default:
			r = 20;
			break;
		}
		r;
	});
}

/*
 * check-name: switch jumps into statement expression
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
switch-stmtexpr.c:9:26: error: switch jumps into statement expression
switch-stmtexpr.c:5:9:    switch starts here
switch-stmtexpr.c:10:16: error: switch jumps into statement expression
switch-stmtexpr.c:5:9:    switch starts here
switch-stmtexpr.c:11:12: error: switch jumps into statement expression
switch-stmtexpr.c:5:9:    switch starts here
switch-stmtexpr.c:24:9: error: switch jumps into statement expression
switch-stmtexpr.c:22:9:    switch starts here
switch-stmtexpr.c:26:9: error: switch jumps into statement expression
switch-stmtexpr.c:22:9:    switch starts here
 * check-error-end
 */
