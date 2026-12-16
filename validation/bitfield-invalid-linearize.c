struct S {
	int b : 33;
};

void set_b(struct S *s)
{
	s->b = 0;
}

int get_b(struct S *s)
{
	return s->b;
}

/*
 * check-name: bitfield-invalid-linearize
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
bitfield-invalid-linearize.c:2:15: error: bitfield 'b' is wider (33) than its type (int)
 * check-error-end
 */
