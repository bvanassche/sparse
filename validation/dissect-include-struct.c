/*
 * Struct and union tags, typedefs and macros from an '-include' file are
 * bound in the global scope. Report them like those of the main file.
 */
int f(struct ps *p, union pu *u, pt x)
{
	return p->a + u->b + x + PM;
}

/*
 * check-name: dissect-include-struct
 * check-command: test-dissect --param=dissect-show-all-symbols -include ./dissect-include-struct.inc $file
 *
 * check-output-ignore
 * check-output-contains: def   s ps  *struct ps
 * check-output-contains: def   s pu  *union pu
 * check-output-contains: def   t pt  *int
 * check-output-contains: def   d PM
 * check-output-excludes: def   v PM
 * check-output-excludes: def   v pt
 */
