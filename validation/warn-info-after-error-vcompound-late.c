struct s_late {
	int a;
} gs_late = { .a = ({ (void)get_pre_rec_err(); 42; }) };

/*
 * check-name: warn-info-after-error-vcompound-late
 * check-command: sparse -Wno-decl -vcompound -include ./warn-info-after-error-vcompound-late.inc ./warn-info-after-error-vcompound-late-tu1.inc $file
 *
 * check-error-start
./warn-info-after-error-vcompound-late-tu1.inc: note: in included file (through builtin):
./warn-info-after-error-vcompound-late.inc:3:25: error: incompatible types in conditional expression (different types):
./warn-info-after-error-vcompound-late.inc:3:25:    int
./warn-info-after-error-vcompound-late.inc:3:25:    void *
warn-info-after-error-vcompound-late.c: note: in included file (through builtin):
./warn-info-after-error-vcompound-late.inc:3:25: error: incompatible types in conditional expression (different types):
./warn-info-after-error-vcompound-late.inc:3:25:    int
./warn-info-after-error-vcompound-late.inc:3:25:    void *
warn-info-after-error-vcompound-late.c:3:3: struct s_late [addressable] [toplevel] gs_late: compound size 4, alignment 4
 * check-error-end
 */
