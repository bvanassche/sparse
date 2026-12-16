/*
 * Adding packed or aligned attributes on a fixed-type enum forward declaration
 * must advance tag_def_gen and defined_gen so cached preamble inline bodies
 * re-evaluate with the updated enum attributes.
 */
enum __attribute__((packed)) E15 : int;

int (*fp2_15)(void) = use_packed15;

/*
 * check-name: inline-preamble-enum-packed-intra
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./inline-preamble-enum-packed-intra.inc ./inline-preamble-enum-packed-intra-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$0
 * check-output-contains: ret\.32 *\$1
 */
