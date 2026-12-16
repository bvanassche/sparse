int dead_deep_subscript(int *a)
{
	if (0)
		return *(a + *(a + *(a + *(a + *(a + *(a + *(a + *(a +
		       *(a + *(a + *(a + *(a + *(a + *(a + *(a + *(a +
		       *(a + *(a + *(a + *(a + *(a + *(a + *(a + *(a +
		       *(a + *(a + *(a + *(a + 1))))))))))))))))))))))))))));
	return 0;
}

int dead_deep_subscript_cond(int *a, int i)
{
	if (*(a + *(a + *(a + *(a + *(a + *(a + *(a + *(a +
	    *(a + *(a + *(a + *(a + *(a + *(a + *(a + *(a +
	    *(a + *(a + *(a + *(a + *(a + *(a + *(a + *(a +
	    i)))))))))))))))))))))))))
		return 1;
	return 0;
}

/*
 * check-name: dead-if-deep-subscript
 * check-command: sparse -Wno-decl $file
 */
