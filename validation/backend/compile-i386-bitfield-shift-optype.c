struct S_bi {
	_BitInt(40) bf : 36;
};

struct S_bool {
	_Bool b : 1;
};

unsigned long long shl_bi(struct S_bi *p, int c)
{
	p->bf <<= c;
	return (unsigned long long)p->bf;
}

int shl_bool(struct S_bool *p, _BitInt(8) c)
{
	p->b <<= c;
	return p->b;
}

/*
 * check-name: compile-i386-bitfield-shift-optype
 * check-command: compile -Wno-decl $file
 * check-output-ignore
 * check-output-excludes: sarl[[:space:]]*\\$31
 * check-output-excludes: movsxb.*%edx
 */
