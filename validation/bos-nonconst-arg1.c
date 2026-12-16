/*
 * expand_object_size() must not default a non-constant arg1 to type 0.
 */
unsigned long f_param(char *p, int t)
{
	return __builtin_object_size(p, t);
}

/*
 * check-name: bos-nonconst-arg1
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: call\\.64 .*<- __builtin_object_size, %arg1, %arg2
 */
