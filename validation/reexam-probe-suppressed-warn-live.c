struct flex {
	int x;
	long data[];
};

struct probe_live_arr {
	struct flex arr[2];
};

struct probe_live_nested {
	struct flex nested;
};

static unsigned long probe_then_live(char *p)
{
	unsigned long sum = 0;

	sum += __builtin_object_size(
		__builtin_choose_expr(
			(sizeof(struct probe_live_arr) +
			 sizeof(struct probe_live_nested), 1),
			p, p),
		0);
	sum += sizeof(struct probe_live_arr);
	sum += sizeof(struct probe_live_nested);
	sum += sizeof(struct probe_live_arr);
	sum += sizeof(struct probe_live_nested);
	return sum;
}

/*
 * check-name: suppressed probe type warnings replay on live use
 * check-command: sparse -Wflexible-array-array -Wflexible-array-nested -Wno-decl $file
 *
 * check-error-start
reexam-probe-suppressed-warn-live.c:7:24: warning: array of flexible structures
reexam-probe-suppressed-warn-live.c:11:21: warning: nested flexible array
 * check-error-end
 */
