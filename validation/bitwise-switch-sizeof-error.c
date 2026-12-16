static void test_error_in_dead_case(void)
{
	switch (sizeof(int)) {
	case 2:
		(void)undeclared_symbol;
		break;
	case 4:
		break;
	}
}

/*
 * check-name: errors are still reported in dead switch branches
 * check-error-start
bitwise-switch-sizeof-error.c:5:23: error: undefined identifier 'undeclared_symbol'
 * check-error-end
 */
