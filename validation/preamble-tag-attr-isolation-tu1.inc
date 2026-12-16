struct __attribute__((designated_init)) S;
union __attribute__((transparent_union)) U;

struct S_post __attribute__((designated_init));
union U_post __attribute__((transparent_union));

struct __attribute__((designated_init)) S_def_pre s_pre_var;
struct S_def_post __attribute__((designated_init)) s_post_var;

union __attribute__((transparent_union)) U_def_pre u_pre_var;
union U_def_post __attribute__((transparent_union)) u_post_var;
