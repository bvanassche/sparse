#define __as1 __attribute__((address_space(1)))
#define __as2 __attribute__((address_space(2)))

struct sf_late_as;
extern struct sf_late_as __as2 g_late_as;
extern struct sf_late_as __as2 g_late_as;

struct sf_late_size;
struct s_late_size {
	struct sf_late_size e;
} __as1;
extern struct s_late_size __as2 g_late_size;
extern struct s_late_size __as2 g_late_size;
