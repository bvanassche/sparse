struct g0_inc {
	int a;
	int b;
};

_Static_assert(sizeof(g0_inc_t) == 2 * sizeof(int), "typeof");

struct g0_inc_wrap {
	g0_inc_arr_t a;
	int tail;
};

_Static_assert(sizeof(struct g0_inc_wrap) == 5 * sizeof(int), "array");

/*
 * check-name: multi-tu-gen0-incomplete-b
 * check-command: sparse -std=c11 -Wno-decl -include ./multi-tu-gen0-incomplete.h $file
 */
