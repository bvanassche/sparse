const unsigned short *f_u16(void)
{
	return u"é" "a";
}

const unsigned int *f_u32(void)
{
	return U"é" "a";
}

const __WCHAR_TYPE__ *f_wide(void)
{
	return L"é" "a";
}

/*
 * check-name: UTF-16/UTF-32/wide UTF-8 string literal concatenation
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret\..*"[\\]351a"
 * check-output-excludes: [\\]303[\\]251
 */
