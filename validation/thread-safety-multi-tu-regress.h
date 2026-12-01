struct mtu_reg_lock;
struct __attribute__((capability("mutex"))) mtu_ord_mu { int v; };
extern struct mtu_ord_mu mtu_ord_a, mtu_ord_b;
void mtu_ord_lock(struct mtu_ord_mu *m) __attribute__((acquire_capability(m)));
void mtu_ord_unlock(struct mtu_ord_mu *m) __attribute__((release_capability(m)));
