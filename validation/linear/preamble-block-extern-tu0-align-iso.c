/*
 * Block-scope extern redeclarations inside preamble inline functions must
 * preserve their own alignment rather than inheriting aligned(16) from the
 * TU0 preamble object definition.
 */
int tu2_plain(void)
{
	return blk_plain_short(0);
}

int tu2_dep_plain(void)
{
	return blk_dep_plain_short(0);
}

/*
 * check-name: preamble-block-extern-tu0-align-iso
 * check-command: test-linearize -std=gnu23 -Wno-decl -include linear/preamble-block-extern-tu0-align-iso.inc linear/preamble-block-extern-tu0-align-iso-tu0.inc linear/preamble-block-extern-tu0-align-iso-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ret\\.32[[:space:]][[:space:]]*\\$16$
 * check-output-pattern(4): ret\\.32[[:space:]][[:space:]]*\\$2$
 */
