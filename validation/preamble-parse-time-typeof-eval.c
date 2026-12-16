/*
 * Parse-time constant/type evaluators in the preamble (enum values, bitfield
 * widths, _BitInt widths, array designators, context attributes, _Alignas on
 * typenames and expressions, struct and array typedefs) must evaluate readonly
 * clones so they do not freeze preamble deferred typeof types across TUs.
 */
struct sf4 {
	int x;
} __attribute__((address_space(1)));

_Static_assert(sizeof(bw4_t) == 8 && sizeof(struct box4) == 8 &&
	       sizeof(arr4_t) == 16, "tu1");

/*
 * check-name: preamble-parse-time-typeof-eval
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-parse-time-typeof-eval.inc ./preamble-parse-time-typeof-eval-tu0.inc $file
 */
