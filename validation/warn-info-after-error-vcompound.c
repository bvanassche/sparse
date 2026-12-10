static struct s_compound { int a; } gs = { .a = 1 };

/*
 * check-name: warn-info-after-error-vcompound
 * check-command: sparse -Wno-decl -vcompound ./warn-info-after-error-vcompound-tu1.inc $file
 *
 * check-error-start
./warn-info-after-error-vcompound-tu1.inc:1:69: error: incompatible types in comparison expression (different modifiers):
./warn-info-after-error-vcompound-tu1.inc:1:69:    int *
./warn-info-after-error-vcompound-tu1.inc:1:69:    int [noderef] *
warn-info-after-error-vcompound.c:1:37: struct s_compound static [toplevel] gs: compound size 4, alignment 4
 * check-error-end
 */
