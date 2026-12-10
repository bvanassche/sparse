int outer(void)
{
	auto int inner(void);
	auto int inner2(void), inner3(void);
	return inner() + inner2() + inner3();
}

/*
 * check-name: nested-functions-auto-dissect
 * check-command: test-dissect $file
 *
 * check-output-ignore
 * check-output-contains: 3:18  outer            def \\. f inner
 * check-output-contains: 4:18  outer            def \\. f inner2
 * check-output-contains: 4:32  outer            def \\. f inner3
 */
