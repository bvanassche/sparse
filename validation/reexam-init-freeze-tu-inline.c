/*
 * Cloned preamble static inline locals, compound literals, C23 static
 * compound literals, and GCC union casts (direct, typeof, typeof_unqual,
 * examined typedef typeof, both inlined and uninlined) must receive TU-scoped
 * layout freezes rather than leaking permanent freezes across translation
 * units. Uncloned static locals in preamble inline functions must still freeze
 * permanently.
 */
enum e_loc : unsigned char { EL_A = 1 } __attribute__((aligned(16)));
enum e_cl : unsigned char { ECL_A = 1 } __attribute__((aligned(16)));
enum e_scl : unsigned char { ESCL_A = 1 } __attribute__((aligned(16)));
enum e_uc : unsigned char { EUC_A = 1 } __attribute__((aligned(16)));
enum e_uc_to : unsigned char { EUCTO_A = 1 } __attribute__((aligned(16)));
enum e_uc_tou : unsigned char { EUCTOU_A = 1 } __attribute__((aligned(16)));
enum e_uc_tdto : unsigned char { EUCTDTO_A = 1 } __attribute__((aligned(16)));
enum e_uc_uninl : unsigned char { EUCU_A = 1 } __attribute__((aligned(16)));
enum e_uninl : unsigned char { EUN_A = 1 } __attribute__((aligned(16)));
enum e_stat : unsigned char { EST_A = 1 } __attribute__((aligned(16)));

_Static_assert(_Alignof(struct box_loc) == 16 && sizeof(struct box_loc) == 32, "loc");
_Static_assert(_Alignof(struct box_cl) == 16 && sizeof(struct box_cl) == 32, "cl");
_Static_assert(_Alignof(struct box_scl) == 16 && sizeof(struct box_scl) == 32, "scl");
_Static_assert(_Alignof(struct box_uc) == 16 && sizeof(struct box_uc) == 32, "uc");
_Static_assert(_Alignof(struct box_uc_to) == 16 && sizeof(struct box_uc_to) == 32, "uc_to");
_Static_assert(_Alignof(struct box_uc_tou) == 16 && sizeof(struct box_uc_tou) == 32, "uc_tou");
_Static_assert(_Alignof(struct box_uc_tdto) == 16 && sizeof(struct box_uc_tdto) == 32, "uc_tdto");
_Static_assert(_Alignof(struct box_uc_uninl) == 16 && sizeof(struct box_uc_uninl) == 32, "uc_uninl");
_Static_assert(_Alignof(struct box_uninl) == 16 && sizeof(struct box_uninl) == 32, "uninl");
_Static_assert(_Alignof(struct box_stat) == 1 && sizeof(struct box_stat) == 2, "stat frozen");

/*
 * check-name: reexam-init-freeze-tu-inline
 * check-command: sparse -std=gnu23 -Wno-decl -include ./reexam-init-freeze-tu-inline.inc ./reexam-init-freeze-tu-inline-tu1.inc $file
 */
