static int foo(int x)
{
	return x + 1;
}

/*
 * check-name: c2xml-fn-endpos
 * check-command: c2xml $file
 * check-output-ignore
 * check-output-contains: <symbol type="node".*ident="foo".*end-line="4" end-col="1"
 */
