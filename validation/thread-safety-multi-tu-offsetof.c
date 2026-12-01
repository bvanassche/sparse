struct S {
	int pad;
	int x;
};

unsigned long get_a(void)
{
	return get_off();
}

/*
 * check-name: thread-safety-multi-tu-offsetof
 * check-command: test-linearize -Wno-decl -include ./thread-safety-multi-tu-offsetof.h $file ./thread-safety-multi-tu-offsetof-b.c
 *
 * check-output-ignore
 * check-output-contains: ret\\.64 *\\$4
 * check-output-contains: ret\\.64 *\\$12
 */
