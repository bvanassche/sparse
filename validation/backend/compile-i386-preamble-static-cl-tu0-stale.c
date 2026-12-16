struct __attribute__((packed)) sf {
	int x;
};

int tu1_fn(void)
{
	return *get_sz() + (int)*get_s_cl() + get_agg_cl()->x;
}

/*
 * check-name: compile-i386-preamble-static-cl-tu0-stale
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl -include backend/compile-i386-preamble-static-cl-tu0-stale.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): \\.long[[:space:]]*1$
 * check-output-pattern(1): \\.quad[[:space:]]*2$
 * check-output-pattern(2): \\.long[[:space:]]*4$
 * check-output-pattern(1): \\.quad[[:space:]]*8$
 */
