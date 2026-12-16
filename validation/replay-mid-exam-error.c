struct Inner {
	int n;
	int a[];
};

struct Outer {
	int bad_arr[undef_id];
	struct Inner arr[2];
};

int first_fn(void)
{
	struct Outer o;
	return sizeof(o);
}

int second_fn(void)
{
	struct Outer o;
	return sizeof(o);
}

/*
 * check-name: replay-mid-exam-error
 * check-command: sparse -std=gnu23 -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
replay-mid-exam-error.c:7:21: error: undefined identifier 'undef_id'
replay-mid-exam-error.c:7:21: error: bad constant expression type
replay-mid-exam-error.c:7:13: error: flexible array member 'bad_arr' is not last
replay-mid-exam-error.c:8:25: warning: array of flexible structures
 * check-error-end
 */
