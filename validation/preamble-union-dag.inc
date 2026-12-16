union U0 { int a; };
union U1 { union U0 a, b, c, d, e, f, g, h; };
union U2 { union U1 a, b, c, d, e, f, g, h; };
union U3 { union U2 a, b, c, d, e, f, g, h; };
union U4 { union U3 a, b, c, d, e, f, g, h; };
union U5 { union U4 a, b, c, d, e, f, g, h; };
union U6 { union U5 a, b, c, d, e, f, g, h; };
union U7 { union U6 a, b, c, d, e, f, g, h; };
union U8 { union U7 a, b, c, d, e, f, g, h; };
union U9 { union U8 a, b, c, d, e, f, g, h; };
union U10 { union U9 a, b, c, d, e, f, g, h; };
union U11 { union U10 a, b, c, d, e, f, g, h; };
union U12 { union U11 a, b, c, d, e, f, g, h; };

extern union U12 g_dag;
