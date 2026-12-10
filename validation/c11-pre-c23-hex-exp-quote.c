#define IGN(...)

void foo(void)
{
	IGN(0x1p0'a');
	IGN(0x1P+2'F');
	IGN(0x1.2p-1'f');
}

/*
 * check-name: c11-pre-c23-hex-exp-quote
 * check-command: sparse -std=c11 -Wno-decl $file
 */
