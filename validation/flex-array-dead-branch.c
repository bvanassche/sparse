struct flex {
	int x;
	long data[];
};

struct dead_only {
	struct flex arr[2];
};

struct dead_first_array {
	struct flex arr[2];
};

struct dead_first_nested {
	struct flex nested;
};

struct switch_dead_first {
	struct flex arr[2];
};

struct rings {
	struct flex cqes[2];
};

static inline int wake_rings(struct rings *r)
{
	return r->cqes[0].x;
}

static unsigned long test_if_dead_then_live(struct rings *r, int cond, int n)
{
	typedef int vla_dead_first[n];
	typedef int vla_dead_only[n];
	unsigned long sum = 0;

	if (0) {
		sum += sizeof(struct dead_only);
		sum += sizeof(struct dead_first_array);
		sum += sizeof(struct dead_first_nested);
		sum += sizeof(vla_dead_only);
		sum += sizeof(vla_dead_first);
	}

	switch (sizeof(char)) {
	case 4:
		sum += sizeof(struct switch_dead_first);
		break;
	default:
		break;
	}

	if (wake_rings(r) || cond)
		sum += 1;

	sum += sizeof(struct dead_first_array);
	sum += sizeof(struct dead_first_nested);
	sum += sizeof(struct switch_dead_first);
	sum += sizeof(vla_dead_first);
	return sum;
}

typedef struct flex flex_arr[2];
typedef struct flex flex_arr_dead[2];

static void test_ptr_to_arr(int n)
{
	typedef int vla_ptr_live[n];
	typedef int vla_ptr_dead[n];

	if (0) {
		flex_arr *p1;
		flex_arr_dead *pd;
		vla_ptr_live *v1;
		vla_ptr_dead *vd;
		(void)p1;
		(void)pd;
		(void)v1;
		(void)vd;
	}
	flex_arr *p2;
	vla_ptr_live *v2;
	(void)p2;
	(void)v2;
}

/*
 * check-name: suppressed type warnings replay on live use
 * check-command: sparse -Wflexible-array-array -Wflexible-array-nested -Wvla $file
 *
 * check-error-start
flex-array-dead-branch.c:23:25: warning: array of flexible structures
flex-array-dead-branch.c:11:24: warning: array of flexible structures
flex-array-dead-branch.c:15:21: warning: nested flexible array
flex-array-dead-branch.c:19:24: warning: array of flexible structures
flex-array-dead-branch.c:33:36: warning: Variable length array is used.
flex-array-dead-branch.c:63:29: warning: array of flexible structures
flex-array-dead-branch.c:68:34: warning: Variable length array is used.
 * check-error-end
 */
