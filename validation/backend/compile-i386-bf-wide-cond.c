/*
 * Conditions on bitfields whose width is not a multiple of 32 bits must
 * test all words that hold bits of the value: 33..63-bit values occupy
 * two words and 65..96-bit values occupy three words.
 */
struct BF40 {
	unsigned a : 4;
	unsigned long long b : 40;
};

struct BI65 {
	unsigned _BitInt(128) b : 65;
	unsigned _BitInt(128) c : 63;
};

extern struct BF40 mk40(void);
extern struct BI65 mk65(void);

int if40(void)
{
	if (mk40().b)
		return 1;
	return 0;
}

int while40(void)
{
	while (mk40().b)
		return 1;
	return 0;
}

int dowhile40(void)
{
	int c = 0;

	do {
		if (++c > 2)
			break;
	} while (mk40().b);
	return c;
}

int not40(void)
{
	return !mk40().b;
}

int sel40(int x, int y)
{
	return mk40().b ? x : y;
}

int switch40(void)
{
	switch (mk40().b) {
	case 0:
		return 10;
	case 0xab00000000ULL:
		return 20;
	}
	return 30;
}

int if65(void)
{
	if (mk65().b)
		return 1;
	return 0;
}

int switch65(void)
{
	switch (mk65().b) {
	case 0x10000000000000000uwb:
		return 20;
	}
	return 30;
}

/*
 * check-name: compile-i386-bf-wide-cond
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^if40:
 * check-output-contains: ^while40:
 * check-output-contains: ^dowhile40:
 * check-output-contains: ^not40:
 * check-output-contains: ^sel40:
 * check-output-contains: ^switch40:
 * check-output-contains: ^if65:
 * check-output-contains: ^switch65:
 * check-output-pattern(7): orl[[:space:]]*[0-9]*(%esp), %eax
 * check-output-contains: cmpl[[:space:]]*\\$171, %edx
 * check-output-contains: cmpl[[:space:]]*\\$1, %eax
 */
