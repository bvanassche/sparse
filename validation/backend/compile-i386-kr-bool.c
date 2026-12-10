/*
 * Verify compile-i386 normalizes K&R _Bool (and _Bool-backed enum) parameters
 * from their promoted 32-bit int stack slot on function entry, while narrow
 * char and short K&R parameters truncate via narrow loads.
 */
enum eb : _Bool { EB0, EB1 };

int f_bool(x)
	_Bool x;
{
	return x;
}

int f_eb(x)
	enum eb x;
{
	return x;
}

int f_sc(x)
	signed char x;
{
	return x;
}

int f_sh(x)
	short x;
{
	return x;
}

/*
 * check-name: compile-i386-kr-bool
 * check-command: compile --arch=i386 -std=gnu17 -Wno-decl -Wno-old-style-definition $file
 *
 * check-output-ignore
 * check-output-pattern(2): testl[[:space:]]*%edx, %edx
 * check-output-pattern(2): setnz[[:space:]]*%al
 * check-output-contains: movsxb[[:space:]]*8(%esp), %eax
 * check-output-contains: movsxw[[:space:]]*8(%esp), %eax
 */
