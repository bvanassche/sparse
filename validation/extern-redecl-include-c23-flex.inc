enum ef : unsigned char;

struct box_flex {
	enum ef v;
	int fam[];
};
struct outer_flex {
	struct box_flex f;
};
extern struct outer_flex gof;
extern struct outer_flex gof;
