struct sf {
	int x;
} __attribute__((address_space(1)));

int tu2_g(void)
{
	return get_sz_typeof() + get_sz_typeof_unqual();
}

/*
 * check-name: inline-preamble-static-cl-typeof
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl -include ./linear/inline-preamble-static-cl-typeof.inc ./linear/inline-preamble-static-cl-typeof-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$4$
 * check-output-contains: ret\.32 *\$12$
 */
