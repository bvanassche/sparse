struct flex {
	int x;
	long data[];
};

struct switch_dead_only {
	struct flex arr[2];
};

struct switch_dead_first {
	struct flex arr[2];
};

struct switch_nested_dead_first {
	struct flex nested;
};

static unsigned long test_switch_dead_then_live(void)
{
	unsigned long sum = 0;

	switch (sizeof(char)) {
	case 4:
		sum += sizeof(struct switch_dead_only);
		sum += sizeof(struct switch_dead_first);
		sum += sizeof(struct switch_nested_dead_first);
		break;
	default:
		break;
	}

	sum += sizeof(struct switch_dead_first);
	sum += sizeof(struct switch_nested_dead_first);
	return sum;
}

/*
 * check-name: suppressed type warnings replay after dead switch branch
 * check-command: sparse -Wflexible-array-array -Wflexible-array-nested $file
 *
 * check-error-start
flex-array-dead-branch.c:11:24: warning: array of flexible structures
flex-array-dead-branch.c:15:21: warning: nested flexible array
 * check-error-end
 */
