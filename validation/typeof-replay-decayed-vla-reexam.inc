extern int dyn_n;
enum e_v : unsigned char;
struct box_v {
	char pad;
	enum e_v e;
};

void fn_proto(int a[sizeof(struct box_v) == 32 ? 1 : dyn_n]);
void fn_still_vla(int a[sizeof(struct box_v) == 99 ? 1 : dyn_n]);
