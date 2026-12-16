#define __bitwise __attribute__((bitwise))

typedef enum { EA_0, EA_1 } __bitwise bw_anon_e;
typedef enum e_named { EN_0, EN_1 } __bitwise bw_named_e;
typedef enum __bitwise e_pre_def { EP_0, EP_1 } bw_pre_e;
typedef enum : unsigned int { EC_0, EC_1 } __bitwise bw_c23_e;
enum e_decl { ED_0 };
typedef enum __bitwise e_decl bw_redecl_e;
typedef enum { EM_0 } __attribute__((mode(QI), bitwise)) bw_mode_e;
typedef enum { EPK_0 } __attribute__((packed, bitwise)) bw_packed_e;
typedef enum { EC23_0 } [[gnu::bitwise]] bw_c23_attr_e;
enum e_fwd : unsigned char;
typedef enum __bitwise e_fwd bw_fwd_e;
enum e_fwd : unsigned char { EF_0 = 1 };

static bw_anon_e g1, g1b;
static bw_named_e g2;
static bw_pre_e g3;
static bw_c23_e g4;
static bw_redecl_e g5;
static bw_mode_e g6;
static bw_packed_e g7;
static bw_c23_attr_e g8;
static bw_fwd_e g9;

enum __bitwise be_standalone { BES_0 = 0, BES_1 = 1 };
enum __bitwise be_post { BEP_0 = 0 } __bitwise;
enum be_redecl { BER_0 = 0 };
enum __bitwise be_redecl;
enum __bitwise be_small : unsigned short { BESM_0 = 0 };
enum __bitwise be_fwd_fixed : unsigned char;
enum __bitwise be_fwd_fixed : unsigned char { BEFF_0, BEFF_1 };
typedef enum __bitwise be_fwd_fixed bw_fwd_fixed_t;
enum plain_tag_only { PTO_0 = 0 };
typedef enum plain_tag_only __bitwise bw_from_plain_tag;
typedef enum __bitwise E_bf5 { BF5_A = 1 } E_bf5_t;
enum __bitwise E2_bf5 { BF5_B = 1 } g_bf5;
struct S_bf5 {
	enum __bitwise E3_bf5 { BF5_C = 1 } m;
	int p;
};

static void test(int plain, struct S_bf5 *sbf)
{
	g1 = g1b;
	g1 = EA_0;
	g2 = EN_0;
	g3 = EP_0;
	g4 = EC_0;
	g5 = ED_0;
	g6 = EM_0;
	g7 = EPK_0;
	g8 = EC23_0;
	g9 = EF_0;
	g1 = plain;
	g2 = plain;
	g3 = plain;
	g4 = plain;
	g5 = plain;
	g6 = plain;
	g7 = plain;
	g8 = plain;
	g9 = plain;
	plain = ~g6;
	plain = ~g7;
	plain = ~g9;
	(void)plain;

	enum be_standalone s1 = plain;
	enum be_post s2 = plain;
	enum be_redecl s3 = plain;
	enum be_small s4 = plain;
	enum be_small s5 = ~s4;
	enum be_fwd_fixed s6 = BEFF_0;
	bw_fwd_fixed_t s7 = BEFF_1;
	enum plain_tag_only ok_plain = plain;
	bw_from_plain_tag bad_td = plain;
	E_bf5_t ok_bf5 = BF5_A;
	enum E_bf5 bad_bf5 = plain;
	enum E2_bf5 ok_bf5_2 = BF5_B;
	g_bf5 = BF5_B;
	g_bf5 = plain;
	sbf->m = BF5_C;
	sbf->m = plain;
	s6 = plain;
	s7 = plain;
	(void)s1; (void)s2; (void)s3; (void)s4; (void)s5; (void)s6; (void)s7;
	(void)ok_plain; (void)bad_td; (void)ok_bf5; (void)bad_bf5; (void)ok_bf5_2;
}

/*
 * check-name: bitwise-tag-enum-attr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-tag-enum-attr.c:27:38: warning: duplicate [bitwise]
bitwise-tag-enum-attr.c:55:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:55:12:    expected restricted bw_anon_e enum bw_anon_e static [assigned] [toplevel] [usertype] g1
bitwise-tag-enum-attr.c:55:12:    got int plain
bitwise-tag-enum-attr.c:56:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:56:12:    expected restricted e_named enum e_named static [assigned] [toplevel] [usertype] g2
bitwise-tag-enum-attr.c:56:12:    got int plain
bitwise-tag-enum-attr.c:57:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:57:12:    expected restricted e_pre_def enum e_pre_def static [assigned] [toplevel] [usertype] g3
bitwise-tag-enum-attr.c:57:12:    got int plain
bitwise-tag-enum-attr.c:58:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:58:12:    expected restricted bw_c23_e enum bw_c23_e static [assigned] [toplevel] [usertype] g4
bitwise-tag-enum-attr.c:58:12:    got int plain
bitwise-tag-enum-attr.c:59:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:59:12:    expected restricted e_decl enum e_decl static [assigned] [toplevel] [usertype] g5
bitwise-tag-enum-attr.c:59:12:    got int plain
bitwise-tag-enum-attr.c:60:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:60:12:    expected restricted bw_mode_e enum bw_mode_e static [assigned] [toplevel] [usertype] g6
bitwise-tag-enum-attr.c:60:12:    got int plain
bitwise-tag-enum-attr.c:61:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:61:12:    expected restricted bw_packed_e enum bw_packed_e static [assigned] [toplevel] [usertype] g7
bitwise-tag-enum-attr.c:61:12:    got int plain
bitwise-tag-enum-attr.c:62:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:62:12:    expected restricted bw_c23_attr_e enum bw_c23_attr_e static [assigned] [toplevel] [usertype] g8
bitwise-tag-enum-attr.c:62:12:    got int plain
bitwise-tag-enum-attr.c:63:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:63:12:    expected restricted e_fwd enum e_fwd static [assigned] [toplevel] [usertype] g9
bitwise-tag-enum-attr.c:63:12:    got int plain
bitwise-tag-enum-attr.c:64:15: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:64:15:    expected int plain
bitwise-tag-enum-attr.c:64:15:    got fouled restricted bw_mode_e
bitwise-tag-enum-attr.c:65:15: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:65:15:    expected int plain
bitwise-tag-enum-attr.c:65:15:    got fouled restricted bw_packed_e
bitwise-tag-enum-attr.c:66:15: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:66:15:    expected int plain
bitwise-tag-enum-attr.c:66:15:    got fouled restricted e_fwd
bitwise-tag-enum-attr.c:69:33: warning: incorrect type in initializer (different base types)
bitwise-tag-enum-attr.c:69:33:    expected restricted be_standalone enum be_standalone s1
bitwise-tag-enum-attr.c:69:33:    got int plain
bitwise-tag-enum-attr.c:70:27: warning: incorrect type in initializer (different base types)
bitwise-tag-enum-attr.c:70:27:    expected restricted be_post enum be_post s2
bitwise-tag-enum-attr.c:70:27:    got int plain
bitwise-tag-enum-attr.c:71:29: warning: incorrect type in initializer (different base types)
bitwise-tag-enum-attr.c:71:29:    expected restricted be_redecl enum be_redecl s3
bitwise-tag-enum-attr.c:71:29:    got int plain
bitwise-tag-enum-attr.c:72:28: warning: incorrect type in initializer (different base types)
bitwise-tag-enum-attr.c:72:28:    expected restricted be_small enum be_small s4
bitwise-tag-enum-attr.c:72:28:    got int plain
bitwise-tag-enum-attr.c:77:36: warning: incorrect type in initializer (different base types)
bitwise-tag-enum-attr.c:77:36:    expected restricted plain_tag_only [usertype] bad_td
bitwise-tag-enum-attr.c:77:36:    got int plain
bitwise-tag-enum-attr.c:79:30: warning: incorrect type in initializer (different base types)
bitwise-tag-enum-attr.c:79:30:    expected restricted E_bf5 enum E_bf5 bad_bf5
bitwise-tag-enum-attr.c:79:30:    got int plain
bitwise-tag-enum-attr.c:82:15: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:82:15:    expected restricted E2_bf5 enum E2_bf5 [addressable] [assigned] [toplevel] g_bf5
bitwise-tag-enum-attr.c:82:15:    got int plain
bitwise-tag-enum-attr.c:84:16: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:84:16:    expected restricted E3_bf5 enum E3_bf5 m
bitwise-tag-enum-attr.c:84:16:    got int plain
bitwise-tag-enum-attr.c:85:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:85:12:    expected restricted be_fwd_fixed enum be_fwd_fixed s6
bitwise-tag-enum-attr.c:85:12:    got int plain
bitwise-tag-enum-attr.c:86:12: warning: incorrect type in assignment (different base types)
bitwise-tag-enum-attr.c:86:12:    expected restricted be_fwd_fixed enum be_fwd_fixed [usertype] s7
bitwise-tag-enum-attr.c:86:12:    got int plain
 * check-error-end
 */
