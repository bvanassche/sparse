struct G0 {
	int x;
	int y;
	int z;
};

_Static_assert(sizeof(g0_var) == 3 * sizeof(int), "g0_var size in TU 2");

typedef int g0_mutex_t;
extern g0_mutex_t g0_mu;
void g0_need(void) __attribute__((requires_capability(g0_mu)));

/*
 * check-name: thread-safety-multi-tu-gen0-node-b
 * check-command: sparse -std=c11 -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-node.h $file
 */
