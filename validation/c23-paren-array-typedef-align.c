typedef int a4 __attribute__((aligned(4)));
typedef struct {
	int x[4];
} s16_td __attribute__((aligned(16)));

static a4 a4_flat[2][2] [[gnu::aligned(8)]];
static a4 (a4_paren[2])[2] [[gnu::aligned(8)]];
static a4 ((a4_3d[2])[2])[2] [[gnu::aligned(8)]];
static a4 (a4_inner_only[2] [[gnu::aligned(8)]])[2];

static_assert(_Alignof(a4_flat) == 8 && _Alignof(a4_flat[0]) == 8, "flat a4");
static_assert(_Alignof(a4_paren) == 8 && _Alignof(a4_paren[0]) == 8, "paren a4");
static_assert(_Alignof(a4_3d) == 8 && _Alignof(a4_3d[0]) == 8 &&
	      _Alignof(a4_3d[0][0]) == 8, "3d paren a4");
static_assert(_Alignof(a4_inner_only) == 8 &&
	      _Alignof(a4_inner_only[0]) == 4, "outer only a4");

static s16_td m_flat[2][2] [[gnu::aligned(4)]];
static s16_td (m_paren[2])[2] [[gnu::aligned(4)]];
static s16_td (m_3d_mid[2][2])[2] [[gnu::aligned(4)]];
static s16_td (m_outer_only[2] [[gnu::aligned(4)]])[2];

static_assert(_Alignof(m_flat) == 4 && _Alignof(m_flat[0]) == 4, "flat s16");
static_assert(_Alignof(m_paren) == 4 && _Alignof(m_paren[0]) == 4, "paren s16");
static_assert(_Alignof(m_3d_mid) == 4 && _Alignof(m_3d_mid[0]) == 4 &&
	      _Alignof(m_3d_mid[0][0]) == 4, "3d mid s16");
static_assert(_Alignof(m_outer_only) == 4 &&
	      _Alignof(m_outer_only[0]) == 16, "outer only s16");

struct Box1 {
	char c;
	a4 m[2][2] [[gnu::aligned(8)]];
};

struct Box1Paren {
	char c;
	a4 (m[2])[2] [[gnu::aligned(8)]];
};

struct Box2 {
	char c;
	s16_td m[2][2] [[gnu::aligned(4)]];
};

struct Box2Paren {
	char c;
	s16_td (m[2])[2] [[gnu::aligned(4)]];
};

static_assert(sizeof(struct Box1) == 24 && _Alignof(struct Box1) == 8 &&
	      __builtin_offsetof(struct Box1, m) == 8, "Box1 layout");
static_assert(sizeof(struct Box1Paren) == 24 &&
	      _Alignof(struct Box1Paren) == 8 &&
	      __builtin_offsetof(struct Box1Paren, m) == 8, "Box1Paren layout");
static_assert(sizeof(struct Box2) == 68 && _Alignof(struct Box2) == 4 &&
	      __builtin_offsetof(struct Box2, m) == 4, "Box2 layout");
static_assert(sizeof(struct Box2Paren) == 68 &&
	      _Alignof(struct Box2Paren) == 4 &&
	      __builtin_offsetof(struct Box2Paren, m) == 4, "Box2Paren layout");

static a4 ((*pa4_paren)[2])[2] [[gnu::aligned(8)]];
s16_td ((*fn_ps16_paren(void))[2])[2] [[gnu::aligned(4)]];
typedef a4 (a4_td_paren[2])[2] [[gnu::aligned(8)]];

static_assert(_Alignof(*pa4_paren) == 8 &&
	      _Alignof((*pa4_paren)[0]) == 8, "ptr paren a4");
static_assert(_Alignof(*fn_ps16_paren()) == 4 &&
	      _Alignof((*fn_ps16_paren())[0]) == 4, "fn ret ptr paren s16");
static_assert(_Alignof(a4_td_paren) == 8 &&
	      _Alignof(a4_td_paren[0]) == 8, "typedef paren a4");

/*
 * check-name: c23-paren-array-typedef-align
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
