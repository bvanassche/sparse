struct g0_ap {
	int a;
};

int g0_ap_use1(struct g0_ap *p)
{
	g0_ap_plain(p);
	return g0_ap_ov(p);
}

/*
 * check-name: overloadable-multi-tu-array-param
 * check-command: sparse -std=c11 -Wno-decl -include ./overloadable-multi-tu-array-param.h $file ./overloadable-multi-tu-array-param-b.c
 * check-description: Array parameters of functions from an -include header
 *	decay again in every translation unit.
 */
