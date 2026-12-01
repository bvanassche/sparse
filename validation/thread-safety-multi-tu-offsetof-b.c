struct S {
	int pad1, pad2, pad3;
	int x;
};

unsigned long get_b(void)
{
	return get_off();
}

/*
 * check-name: thread-safety-multi-tu-offsetof-b
 * check-command: test-linearize -Wno-decl -include ./thread-safety-multi-tu-offsetof.h $file
 *
 * check-output-ignore
 * check-output-contains: ret\.64 *\$12
 */
