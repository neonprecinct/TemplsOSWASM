case 800:{return realBits(power(realValue(a),realValue(b)));}
case 801:{return realBits(realMod(realValue(a),realValue(b)));}
case 802:{F64 x=realValue(a);return realBits(__builtin_fabs(x));}
case 803:{F64 x=realValue(a);return realBits(Sqrt(x));}
case 804:{F64 x=realValue(a);return realBits((x*x));}
case 805:{F64 x=realValue(a);return realBits(__builtin_floor(x));}
case 806:{F64 x=realValue(a);return realBits(Ceil(x));}
case 807:{F64 x=realValue(a);return realBits(__builtin_nearbyint(x));}
case 808:{F64 x=realValue(a);return realBits(__builtin_trunc(x));}
case 809:{F64 x=realValue(a);return realBits((x>0?1.0:x<0?-1.0:0.0));}
case 810:{F64 x=realValue(a);return realBits(mathPower(10,x));}
case 811:{return realBits(Cos(realValue(a)));}
case 812:{return realBits(Sin(realValue(a)));}
case 813:{return realBits(ATan(realValue(a)));}
case 814:{return realBits(Tan(realValue(a)));}
case 815:{return realBits(Exp(realValue(a)));}
case 816:{return realBits(Ln(realValue(a)));}
case 817:{return realBits(Log2(realValue(a)));}
case 818:{return realBits(Log10(realValue(a)));}
case 819:{return realBits(Arg(realValue(a),realValue(b)));}
case 820:{return (I64)realValue(a);}
case 821:{return realBits((F64)a);}
case 822:{return realBits(Pow10I64(a));}
case 823:{return realBits(Rand());}
case 824:{return realBits(now());}
case 825:{return realBits(Clamp(realValue(a),realValue(b),realValue(c)));}
case 826:{return realBits(Min(realValue(a),realValue(b)));}
case 827:{return realBits(Max(realValue(a),realValue(b)));}
case 828:{return realBits(LowPass1(realValue(a),realValue(b),realValue(c),realValue(d)));}
case 829:{F64 *p0=(F64*)(a?checked(a,sizeof(F64),1):NULL);F64 *p1=(F64*)(b?checked(b,sizeof(F64),1):NULL);if(memoryFault)return 0;R2P(p0,p1,realValue(c),realValue(d));return 0;}
case 830:{F64 *p0=(F64*)(a?checked(a,sizeof(F64),1):NULL);F64 *p1=(F64*)(b?checked(b,sizeof(F64),1):NULL);if(memoryFault)return 0;P2R(p0,p1,realValue(c),realValue(d));return 0;}
case 831:{return realBits(Wrap(realValue(a),realValue(b)));}
case 832:{return realBits(ASin(realValue(a)));}
case 833:{return realBits(ACos(realValue(a)));}
case 834:{return realBits(Sinh(realValue(a)));}
case 835:{return realBits(Cosh(realValue(a)));}
case 836:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);Complex *p1=(Complex*)checked(b,sizeof(Complex),0);Complex *p2=(Complex*)checked(c,sizeof(Complex),0);if(memoryFault)return 0;return (U32)CAdd(p0,p1,p2);}
case 837:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);Complex *p1=(Complex*)checked(b,sizeof(Complex),0);Complex *p2=(Complex*)checked(c,sizeof(Complex),0);if(memoryFault)return 0;return (U32)CSub(p0,p1,p2);}
case 838:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);Complex *p1=(Complex*)checked(b,sizeof(Complex),0);Complex *p2=(Complex*)checked(c,sizeof(Complex),0);if(memoryFault)return 0;return (U32)CMul(p0,p1,p2);}
case 839:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);Complex *p1=(Complex*)checked(b,sizeof(Complex),0);Complex *p2=(Complex*)checked(c,sizeof(Complex),0);if(memoryFault)return 0;return (U32)CDiv(p0,p1,p2);}
case 840:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);if(memoryFault)return 0;return (U32)CScale(p0,realValue(b));}
case 841:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);Complex *p1=(Complex*)checked(b,sizeof(Complex),0);if(memoryFault)return 0;return (U32)CCopy(p0,p1);}
case 842:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);if(memoryFault)return 0;return (U32)CEqu(p0,realValue(b),realValue(c));}
case 843:{Complex *p0=(Complex*)checked(a,sizeof(Complex),1);if(b<0||b>1048576)return 0;Complex *p2=(Complex*)checked(c,b*sizeof(Complex),0);Complex *p3=(Complex*)checked(d,sizeof(Complex),0);if(memoryFault)return 0;return (U32)CPoly(p0,b,p2,p3);}
case 844:{I64 *p0=(I64*)checked(a,128,1);I64 *p1=(I64*)checked(b,128,0);I64 *p2=(I64*)checked(c,128,0);if(memoryFault)return 0;return (U32)Mat4x4MulMat4x4Equ(p0,p1,p2);}
case 845:{I64 *p0=(I64*)checked(a,128,1);I64 *p1=(I64*)checked(b,128,0);CTask *t2=c?gxTaskByPtr(c):NULL;if(c&&!t2)return 0;if(memoryFault)return 0;return (U32)Mat4x4MulMat4x4New(p0,p1,t2);}
case 846:{I64 *p0=(I64*)checked(a,128,1);I64 *p1=(I64*)checked(b,128,0);if(memoryFault)return 0;return (U32)Mat4x4Equ(p0,p1);}
case 847:{I64 *p0=(I64*)checked(a,128,1);CTask *t1=b?gxTaskByPtr(b):NULL;if(b&&!t1)return 0;if(memoryFault)return 0;return (U32)Mat4x4New(p0,t1);}
case 848:{I64 *p0=(I64*)checked(a,128,1);if(memoryFault)return 0;return (U32)Mat4x4RotX(p0,realValue(b));}
case 849:{I64 *p0=(I64*)checked(a,128,1);if(memoryFault)return 0;return (U32)Mat4x4RotY(p0,realValue(b));}
case 850:{I64 *p0=(I64*)checked(a,128,1);if(memoryFault)return 0;return (U32)Mat4x4RotZ(p0,realValue(b));}
case 851:{I64 *p0=(I64*)checked(a,128,1);if(memoryFault)return 0;return (U32)Mat4x4Scale(p0,realValue(b));}
case 852:{I64 *p0=(I64*)checked(a,128,1);if(memoryFault)return 0;return (U32)Mat4x4TranslationEqu(p0,b,c,d);}
case 853:{I64 *p0=(I64*)checked(a,128,1);if(memoryFault)return 0;return (U32)Mat4x4TranslationAdd(p0,b,c,d);}
case 854:{CD3I32 *p0=(CD3I32*)checked(a,sizeof(CD3I32),0);CD3I32 *p1=(CD3I32*)checked(b,sizeof(CD3I32),0);if(memoryFault)return 0;return realBits(D3I32Dist(p0,p1));}
case 855:{CD3I32 *p0=(CD3I32*)checked(a,sizeof(CD3I32),0);CD3I32 *p1=(CD3I32*)checked(b,sizeof(CD3I32),0);if(memoryFault)return 0;return D3I32DistSqr(p0,p1);}
case 856:{CD3I32 *p0=(CD3I32*)checked(a,sizeof(CD3I32),0);if(memoryFault)return 0;return realBits(D3I32Norm(p0));}
case 857:{CD3I32 *p0=(CD3I32*)checked(a,sizeof(CD3I32),0);if(memoryFault)return 0;return D3I32NormSqr(p0);}
