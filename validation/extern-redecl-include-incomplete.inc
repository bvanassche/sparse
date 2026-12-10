struct s;
extern struct s v;
extern struct s v;

typedef struct s ts;
extern ts tv;
extern ts tv;

extern typeof(v) v2;
extern typeof(v) v2;

extern struct s sv;
static inline struct s *get_sv(void)
{
	return &sv;
}
static inline struct s *get_sv(void);

struct s_a64;
extern struct s_a64 va64;
extern struct s_a64 va64;

struct s_m;
extern struct s_m mv;

union u;
extern union u uv;
extern union u uv;

enum e64;
extern enum e64 ev64;
extern enum e64 ev64;
void take_e64(enum e64 x);
void take_e64(enum e64 x);

enum e_pack;
extern enum e_pack evp;
extern enum e_pack evp;
extern enum e_pack __attribute__((aligned(2))) evp_a2;
extern enum e_pack __attribute__((aligned(2))) evp_a2;
extern typeof(evp) evp2;
extern typeof(evp) evp2;

enum e_mode;
extern enum e_mode evm;
extern enum e_mode evm;

enum e_u;
extern enum e_u evu;
extern enum e_u evu;
