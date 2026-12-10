#define IGN(...)

void foo(void)
{
	IGN(1'a');
	IGN(1'2);
	IGN(0x1'a');
	IGN(1'0');
	IGN(0x1'dead');
	IGN(0x1'a' + 0x2'b');
}

/*
 * check-name: c11-pre-c23-quote-macro
 * check-command: sparse -std=c11 -Wno-decl $file
 */
