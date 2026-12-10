struct P;
extern int take_p(struct P x);
static int (*get_p(void))(struct P) { return take_p; }

struct Q;
extern int take_q(struct Q x);
static int (*get_q(void))(struct Q) { return take_q; }
