/*
 * Verify bitwise_ptr_mismatch_rec() uses same_restrict_type() so identity
 * pointer casts involving TU0 SYM_RESTRICT snapshots do not emit false
 * -Wbitwise-pointer warnings.
 */
enum E : unsigned short {
	E_A = 1,
};

void test_ptr_snapshot(void)
{
	fn_pre();
}

/*
 * check-name: preamble-bitwise-ptr-snapshot
 * check-command: sparse -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl -include preamble-bitwise-ptr-snapshot.inc $file
 */
