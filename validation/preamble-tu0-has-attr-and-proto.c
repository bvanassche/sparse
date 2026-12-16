/*
 * Evaluating __builtin_has_attribute() on a preamble struct in TU0,
 * inherit_composite_prototype() on a preamble prototype + K&R definition, and
 * examine_node_type() on a preamble typeof_prev redeclaration must clone
 * rather than mutate preamble types so TU1 sees its own struct sf2 attributes.
 */
struct sf2 {
	int x;
} __attribute__((address_space(1)));

_Static_assert(sizeof(struct box2_attr) == sizeof(unsigned short) &&
	       sizeof(struct box2_kr) == sizeof(unsigned short) &&
	       sizeof(struct box2_tp) == sizeof(unsigned short), "tu1");

/*
 * check-name: preamble-tu0-has-attr-and-proto
 * check-command: sparse -std=gnu11 -Wbitwise -Wno-decl -Wno-old-style-definition -include ./preamble-tu0-has-attr-and-proto.inc ./preamble-tu0-has-attr-and-proto-tu0.inc $file
 */
