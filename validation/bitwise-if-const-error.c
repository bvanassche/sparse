static void test_error_in_dead_if(void)
{
	if (sizeof(int) == 2)
		(void)undeclared_if_sym;
	else
		(void)0;
}

/*
 * check-name: errors are still reported in dead constant if branches
 * check-error-start
bitwise-if-const-error.c:4:23: error: undefined identifier 'undeclared_if_sym'
 * check-error-end
 */
