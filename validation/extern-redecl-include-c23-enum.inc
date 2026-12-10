enum ef : unsigned char;
extern enum ef evf;
extern enum ef evf;
extern enum ef ef_arr[4];
extern enum ef ef_arr[4];

typedef enum ef tef;
extern tef tevf;
extern tef tevf;

extern typeof(evf) evf2;
extern typeof(evf) evf2;

struct box {
	char pad;
	enum ef v;
};
extern struct box gb;
extern struct box gb;
extern struct box *gp;
extern struct box *gp;

union ubox {
	char pad;
	enum ef v;
};
extern union ubox gu;
extern union ubox gu;

struct box_arr {
	enum ef a[4];
};
extern struct box_arr gba;
extern struct box_arr gba;

struct box_bf {
	char pad;
	enum ef v : 4;
};
extern struct box_bf gbf;
extern struct box_bf gbf;

struct box_outer {
	char pad;
	struct box b;
};
extern struct box_outer go;
extern struct box_outer go;

typedef enum ef __attribute__((bitwise)) bef;
extern bef bevf;
extern bef bevf;
typedef enum ef __attribute__((bitwise, aligned(32))) bef32;

enum ef_opaque : unsigned char;
typedef enum ef_opaque __attribute__((aligned(4))) aef_opaque;
