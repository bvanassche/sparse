/*
 * Loading or storing through an integer-constant address cast to pointer
 * must convert the integer operand to a pointer before GEP/memop.
 */
int load_const_addr(void)
{
	return *(volatile int *)0x1000;
}

void store_const_addr(int v)
{
	*(volatile int *)0x1000 = v;
}

char load_char_const_addr(void)
{
	return *(volatile char *)0x1000;
}

int load_wide_const_addr(void)
{
	return *(volatile int *)0x100000000ULL;
}

double load_double_const_addr(void)
{
	return *(volatile double *)0x1000;
}

void store_double_const_addr(double v)
{
	*(volatile double *)0x1000 = v;
}

/*
 * check-name: llvm-memop-int-addr
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): load i32, \\(i32\\*\\|ptr\\) inttoptr (.* 4096 to \\(i32\\*\\|ptr\\))
 * check-output-pattern(1): store i32 %ARG1\\., \\(i32\\*\\|ptr\\) inttoptr (.* 4096 to \\(i32\\*\\|ptr\\))
 * check-output-pattern(1): load i8, \\(i8\\*\\|ptr\\) inttoptr (i64 4096 to \\(i8\\*\\|ptr\\))
 * check-output-pattern(1): load i32, \\(i32\\*\\|ptr\\) inttoptr (i64 4294967296 to \\(i32\\*\\|ptr\\))
 * check-output-pattern(1): load double, \\(double\\*\\|ptr\\) inttoptr (i64 4096 to \\(double\\*\\|ptr\\))
 * check-output-pattern(1): store double %ARG1\\., \\(double\\*\\|ptr\\) inttoptr (i64 4096 to \\(double\\*\\|ptr\\))
 */
