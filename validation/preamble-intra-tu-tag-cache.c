bw_t a = 0;

_Static_assert(sizeof(bw_t) == 2, "before bw");
_Static_assert(sizeof(struct box) == 2, "before box");

struct unrelated {
	int z;
};

bw_t b = 0;

void same_id(void)
{
	a = b;
}

struct sf {
	int x;
} __attribute__((packed));

_Static_assert(sizeof(bw_t) == 8, "after bw");
_Static_assert(sizeof(struct box) == 8, "after box");

/*
 * check-name: preamble-intra-tu-tag-cache
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-intra-tu-tag-cache.inc $file
 */
