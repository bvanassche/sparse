/*
 * A parse error in an earlier translation unit must not suppress the
 * warnings of a later translation unit.
 */
#define __noderef __attribute__((noderef))

struct s {
	int v;
};

int deref(struct s __noderef *p)
{
	return p->v;
}

/*
 * check-name: error-suppress-multi-tu
 * check-command: sparse -Wno-decl ./error-suppress-multi-tu.inc $file
 *
 * check-error-start
./error-suppress-multi-tu.inc:1:34: error: Expected ; at end of statement
./error-suppress-multi-tu.inc:1:34: error: got }
./error-suppress-multi-tu.inc:2:0: error: Expected } at end of function
./error-suppress-multi-tu.inc:2:0: error: got end-of-input
error-suppress-multi-tu.c:13:16: warning: dereference of noderef expression
 * check-error-end
 */
