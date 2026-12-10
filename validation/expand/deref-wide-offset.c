constexpr int carr[4] = { 10, 20, 30, 40 };

int ok_add(void)
{
	return *(carr + 1 + 1);
}

int ok_sub(void)
{
	return *(carr + 2 + (-1));
}

int wide_64(void)
{
	return *(carr + 0x40000000ULL);
}

int wide_32(void)
{
	return *(carr + 0x10000000);
}

/*
 * check-name: deref-wide-offset
 * check-command: test-linearize -std=c23 -Wno-decl --arch=x86_64 $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$30
 * check-output-contains: ret\\.32 *\\$20
 * check-output-contains: load\\.32 .*<- 4294967296\\[carr\\]
 * check-output-contains: load\\.32 .*<- 1073741824\\[carr\\]
 * check-output-excludes: ret\\.32 *\\$10
 */
