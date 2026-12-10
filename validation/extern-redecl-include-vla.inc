#define __as1 __attribute__((address_space(1)))

enum ef_as : unsigned char;
void take_ptr_vla_as(int n, enum ef_as (*p)[n]);
void take_ptr_vla_as(int n, enum ef_as (*p)[n]);
void take_ptr_fixed_as(int n, enum ef_as (*p)[4]);
void take_ptr_fixed_as(int n, enum ef_as (*p)[4]);

enum ef_al : unsigned char;
void take_ptr_vla_al(int n, enum ef_al (*p)[n]);
void take_ptr_vla_al(int n, enum ef_al (*p)[n]);
void take_ptr_fixed_al(int n, enum ef_al (*p)[4]);
void take_ptr_fixed_al(int n, enum ef_al (*p)[4]);
