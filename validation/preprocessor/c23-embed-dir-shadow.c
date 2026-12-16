#if __has_embed("sub_dir") != __STDC_EMBED_FOUND__
#error quoted __has_embed did not skip directory
#endif
#if __has_embed(<sub_dir>) != __STDC_EMBED_FOUND__
#error angled __has_embed did not skip directory
#endif

static constexpr unsigned char found[] = {
#embed "sub_dir"
};
static_assert(sizeof(found) == 2, "quoted #embed did not find shadowed file");
static constexpr unsigned char first_q =
#embed "sub_dir" limit(1)
;
static_assert(first_q == 'A', "quoted #embed content mismatch");

static constexpr unsigned char found_angle[] = {
#embed <sub_dir>
};
static_assert(sizeof(found_angle) == 2,
	      "angled #embed did not find shadowed file");
static constexpr unsigned char first_a =
#embed <sub_dir> limit(1)
;
static_assert(first_a == 'A', "angled #embed content mismatch");

/*
 * check-name: c23-embed-dir-shadow
 * check-command: sparse -std=c23 -Wno-decl -Ipreprocessor/c23-embed-dir1 -Ipreprocessor/c23-embed-dir2 $file
 */
