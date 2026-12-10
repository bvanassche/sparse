#ifndef TENTATIVE_PREAMBLE
#define TENTATIVE_PREAMBLE
struct pre;
struct pre pre_obj;
#else
struct pre { int x; };
struct tu;
struct tu tu_obj;
struct tu { int y; };

int use(void)
{
	return pre_obj.x + tu_obj.y;
}
#endif

/*
 * check-name: tentative-incomplete-include
 * check-description: Neither a tentative definition in the -include
 *	preamble whose type is completed in the translation unit nor a
 *	tentative definition completed later in the translation unit is
 *	reported.
 * check-command: sparse -Wno-decl -include $file $file
 */
