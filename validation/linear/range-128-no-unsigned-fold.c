int cmp_s128(__int128 x)
{
	return (x >= 0) && (x <= 5);
}

/*
 * check-name: 128-bit range compare does not fold via 64-bit is_positive()
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: setge\.
 * check-output-excludes: setbe\.
 */
