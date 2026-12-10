/*
 * Verify that -Woverride-init does not warn about overriding an element
 * of a whole-range default initializer of a member at a nonzero offset.
 */
struct s {
	int pad;
	int a[4];
};

static struct s sx = { .a = { [0 ... 3] = 1, [2] = 5 } };

/* Initializing two members of a nested union: must warn. */
struct u {
	int pad;
	union {
		int a;
		int b;
	} y;
};

static struct u ux = { .y = { .a = 0, .b = 0 } };

/*
 * check-name: override-init-nested-whole-range
 * check-command: sparse -Woverride-init $file
 *
 * check-error-start
override-init-nested-whole-range.c:21:32: warning: Initializer entry defined twice
override-init-nested-whole-range.c:21:40:   also defined here
 * check-error-end
 */
