struct g0_ap {
	int a;
	int b;
};

extern double g0_ap_ov(void *p) __attribute__((overloadable));

void g0_ap_use2(struct g0_ap *p)
{
	g0_ap_plain(p);
	_Static_assert(sizeof(g0_ap_ov(p)) == sizeof(int), "exact match wins");
}

/*
 * check-name: overloadable-multi-tu-array-param-b
 * check-command: sparse -std=c11 -Wno-decl -include ./overloadable-multi-tu-array-param.h $file
 */
