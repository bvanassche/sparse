typedef void (*P0)(int, int);
typedef void (*P1)(P0, P0);
typedef void (*P2)(P1, P1);
typedef void (*P3)(P2, P2);
typedef void (*P4)(P3, P3);
typedef void (*P5)(P4, P4);
typedef void (*P6)(P5, P5);
typedef void (*P7)(P6, P6);
typedef void (*P8)(P7, P7);
typedef void (*P9)(P8, P8);
typedef void (*P10)(P9, P9);
typedef void (*P11)(P10, P10);
typedef void (*P12)(P11, P11);
typedef void (*P13)(P12, P12);
typedef void (*P14)(P13, P13);
typedef void (*P15)(P14, P14);
typedef void (*P16)(P15, P15);
typedef void (*P17)(P16, P16);
typedef void (*P18)(P17, P17);
typedef void (*P19)(P18, P18);
typedef void (*P20)(P19, P19);
typedef void (*P21)(P20, P20);
typedef void (*P22)(P21, P21);
typedef void (*P23)(P22, P22);
typedef void (*P24)(P23, P23);
typedef void (*P25)(P24, P24);

typedef void (*Q0)(long, long);
typedef void (*Q1)(Q0, Q0);
typedef void (*Q2)(Q1, Q1);
typedef void (*Q3)(Q2, Q2);
typedef void (*Q4)(Q3, Q3);
typedef void (*Q5)(Q4, Q4);
typedef void (*Q6)(Q5, Q5);
typedef void (*Q7)(Q6, Q6);
typedef void (*Q8)(Q7, Q7);
typedef void (*Q9)(Q8, Q8);
typedef void (*Q10)(Q9, Q9);
typedef void (*Q11)(Q10, Q10);
typedef void (*Q12)(Q11, Q11);
typedef void (*Q13)(Q12, Q12);
typedef void (*Q14)(Q13, Q13);
typedef void (*Q15)(Q14, Q14);
typedef void (*Q16)(Q15, Q15);
typedef void (*Q17)(Q16, Q16);
typedef void (*Q18)(Q17, Q17);
typedef void (*Q19)(Q18, Q18);
typedef void (*Q20)(Q19, Q19);
typedef void (*Q21)(Q20, Q20);
typedef void (*Q22)(Q21, Q21);
typedef void (*Q23)(Q22, Q22);
typedef void (*Q24)(Q23, Q23);
typedef void (*Q25)(Q24, Q24);

void **cast_void(P25 *p)
{
	return (void **)p;
}

Q25 *cast_fn(P25 *p)
{
	return (Q25 *)p;
}

/*
 * check-name: bitwise-pointer-dag
 * check-command: sparse -Wbitwise -Wbitwise-pointer -Wno-decl $file
 */
