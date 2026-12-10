static inline int h_call_mem(void) { int *p = 1; return (int)(long)p; }
static inline int h_paren_call(void) { int *p = 2; return (int)(long)p; }
static inline int h_assign(void) { int *p = 3; return (int)(long)p; }
static inline int h_postinc(void) { int *p = 4; return (int)(long)p; }
static inline int h_preinc(void) { int *p = 5; return (int)(long)p; }
static inline int h_elvis(void) { int *p = 6; return (int)(long)p; }

struct W1 { typeof(&h_call_mem) fp; };
struct W2 { typeof(&h_paren_call) fp; };
struct W3 { typeof(&h_assign) fp; };
struct W4 { typeof(&h_postinc) fp; };
struct W5 { typeof(&h_preinc) fp; };
struct W6 { typeof(&h_elvis) fp; };

struct Holder { struct W1 *(*get)(void); };
extern struct Holder *hp;
extern struct W2 *get_w2(void);
extern struct W3 *pa1, *pa2;
extern struct W4 *ppo;
extern struct W5 *ppr;
extern struct W6 *pel;

static inline void unused_in_preamble(void)
{
	typeof(typeof(hp->get()->fp)) v1;
	typeof(typeof((get_w2)()->fp)) v2;
	typeof(typeof((pa1 = pa2)->fp)) v3;
	typeof(typeof((ppo++)->fp)) v4;
	typeof(typeof((++ppr)->fp)) v5;
	typeof(typeof((pel ?: (void *)0)->fp)) v6;
	(void)v1; (void)v2; (void)v3; (void)v4; (void)v5; (void)v6;
}
