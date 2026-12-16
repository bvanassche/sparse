#define IGN(...)

void foo(void)
{
	IGN(1'a');
	IGN(1'2);
	IGN(0x1'a');
	IGN(1'0');
	IGN(0x1'dead');
	IGN(0x1'a' + 0x2'b');
	IGN(1'2.3');
	IGN(1'2e+3');
	IGN(1'2e-3');
	IGN(0x1'2p+3');
	IGN(0x1'2p-3');
	IGN(0x1'e+2');
	IGN(1'2'a);
	IGN(0x1'2p0'a);
	IGN(0x1'a'p+3);
	IGN(1'0e+'2);
	IGN(1'0.'5);
	IGN(0x1'a+2');
	IGN(1'2+3');
	IGN(0x1'a+2' + 0x3'b+4');
	IGN(1'2+3', 'a');
	IGN(1'2 " ' " ");
}

/*
 * check-name: c11-pre-c23-quote-macro
 * check-command: sparse -std=c11 -Wno-decl $file
 */
