static const struct { const char *name; U64 bits; } realConstants[]={
 {"U64_F64_MAX",0x43F0000000000000ULL},
 {"F64_MAX",0x7FEFFFFFFFFFFFFFULL},
 {"F64_MIN",0xFFEFFFFFFFFFFFFFULL},
 {"inf",0x7FF0000000000000ULL},
 {"\354",0x7FF0000000000000ULL},
 {"pi",0x400921FB54442D18ULL},
 {"\343",0x400921FB54442D18ULL},
 {"exp_1",0x4005BF0A8B145769ULL},
 {"log2_10",0x400A934F0979A371ULL},
 {"log2_e",0x3FF71547652B82FEULL},
 {"log10_2",0x3FD34413509F79FFULL},
 {"loge_2",0x3FE62E42FEFA39EFULL},
 {"sqrt2",0x3FF6A09E667F3BCDULL},
 {"eps",0x3CB0000000000000ULL},
 {"CDATE_YEAR_DAYS",0x4076D3E04189374CULL},
 {"WINMGR_FPS",0x403DF853E2556B28ULL},
};
static F64 Clamp(F64 d,F64 lo,F64 hi)
{//Clamp to F64 [] range.
  if (d<lo)
    return lo;
  if (d>hi)
    return hi;
  return d;
}
static F64 Min(F64 n1,F64 n2)
{//Min of two F64s.
  if (n1<=n2)
    return n1;
  else
    return n2;
}
static F64 Max(F64 n1,F64 n2)
{//Max of two F64s.
  if (n1>=n2)
    return n1;
  else
    return n2;
}
static F64 LowPass1(F64 a,F64 y0,F64 y,F64 dt)
{//First order low pass filter
  dt=Exp(-a*dt);
  return y0*dt+y*(1.0-dt);
}
static U0 R2P(F64 *_mag,F64 *_arg,F64 x,F64 y)
{//Rect to polar
//Returns angle in range (-REAL_PI,REAL_PI]
  if (_arg)
    *_arg=Arg(x,y);
  if (_mag)
    *_mag=Sqrt(x*x+y*y);
}
static U0 P2R(F64 *_x,F64 *_y,F64 mag,F64 arg)
{//Polar to Rect
  if (_x)
    *_x=mag*Cos(arg);
  if (_y)
    *_y=mag*Sin(arg);
}
static F64 Wrap(F64 theta,F64 base)
{//Returns angle in range [base,base+2*REAL_PI)
  F64 res=realMod(theta,2*REAL_PI);
  if (res>=base+2*REAL_PI)
    res-=2*REAL_PI;
  else if (res<base)
    res+=2*REAL_PI;
  return res;
}
static F64 ASin(F64 s)
{//Arc Sin (Inverse Sin).
  F64 c;
  c=s*s;
  if (c>=1.0)
    return REAL_PI/2.0;
  c=Sqrt(1.0-c);
  return ATan(s/c);
}
static F64 ACos(F64 c)
{//Arc Cos (Inverse Cos).
  F64 s;
  if (!c)
    return REAL_PI/2.0;
  s=c*c;
  if (s>=1.0)
    return 0.0;
  s=Sqrt(1.0-s);
  return ATan(s/c);
}
static F64 Sinh(F64 x)
{//Hyperbolic Sine.
  return 0.5*(Exp(x)-Exp(-x));
}
static F64 Cosh(F64 x)
{//Hyperbolic Cosine.
  return 0.5*(Exp(x)+Exp(-x));
}
static Complex *CAdd(Complex *sum,Complex *n1,Complex *n2)
{//sum=n1+n2
  sum->x=n1->x+n2->x;
  sum->y=n1->y+n2->y;
  return sum;
}
static Complex *CSub(Complex *diff,Complex *n1,Complex *n2)
{//diff=n1-n2
  diff->x=n1->x-n2->x;
  diff->y=n1->y-n2->y;
  return diff;
}
static Complex *CMul(Complex *prod,Complex *n1,Complex *n2)
{//prod=n1*n2
  prod->x=n1->x*n2->x-n1->y*n2->y;
  prod->y=n1->x*n2->y+n1->y*n2->x;
  return prod;
}
static Complex *CDiv(Complex *quot,Complex *n1,Complex *n2)
{//quot=n1/n2
  F64 m1,arg1,m2,arg2;
  R2P(&m1,&arg1,n1->x,n1->y);
  R2P(&m2,&arg2,n2->x,n2->y);
  m1/=m2;
  arg1-=arg2;
  quot->x=m1*Cos(arg1);
  quot->y=m1*Sin(arg1);
  return quot;
}
static Complex *CScale(Complex *dst,F64 s)
{//dst*=s
  dst->x*=s;
  dst->y*=s;
  return dst;
}
static Complex *CCopy(Complex *dst,Complex *src)
{//dst=src
  dst->x=src->x;
  dst->y=src->y;
  return dst;
}
static Complex *CEqu(Complex *dst,F64 x,F64 y)
{//dst=(x,y)
  dst->x=x;
  dst->y=y;
  return dst;
}
static Complex *CPoly(Complex *dst,I64 n,Complex *zeros,Complex *x)
{//Eval complex polynomial
  I64 i;
  Complex n1,n2;
  if (n>0) {
    CSub(dst,x,&zeros[0]);
    for (i=1;i<n;i++) {
      CCopy(&n1,dst);
      CMul(dst,&n1,CSub(&n2,x,&zeros[i]));
    }
  } else
    CEqu(dst,1.0,0.0);
  return dst;
}
static I64 *Mat4x4MulMat4x4Equ(I64 *dst,I64 *m1,I64 *m2)
{//Multiply 4x4 matrices and store in dst. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
//Conceptually, the transform m1 is applied after m2
  I64 i,j,k;
  F64 sum;
  for (i=0;i<4;i++) {
    for (j=0;j<4;j++) {
      sum=0;
      for (k=0;k<4;k++)
	sum+=ToF64(m1[k+4*j])*ToF64(m2[i+4*k]);
      dst[i+4*j]=sum/GR_SCALE;
    }
  }
  return dst;
}
static I64 *Mat4x4MulMat4x4New(I64 *m1,I64 *m2,CTask *mem_task)
{//Multiply 4x4 matrices. Return MAlloced matrix. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
//Conceptually, the transform m1 is applied after m2
  I64 *r=(I64*)MAlloc(128,mem_task);return r?Mat4x4MulMat4x4Equ(r,m1,m2):NULL;
}
static I64 *Mat4x4Equ(I64 *dst,I64 *src)
{//Copy 4x4 Rot matrix.
  memcpy(dst,src,sizeof(I64)*16);
  return dst;
}
static I64 *Mat4x4New(I64 *src,CTask *mem_task)
{//Return MAlloced copy of 4x4 Rot matrix.
  I64 *r=(I64*)MAlloc(128,mem_task);return r?Mat4x4Equ(r,src):NULL;
}
static I64 *Mat4x4RotX(I64 *m,F64 theta)
{//Rot matrix about X axis. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  F64 my_cos=Cos(theta)*GR_SCALE,my_sin=Sin(theta)*GR_SCALE;
  I64 r[16],r2[16];
  MemSet(r,0,sizeof(r));
  r[5]=my_cos;
  r[10]=my_cos;
  r[9]=my_sin;
  r[6]=-my_sin;
  r[0]=GR_SCALE;
  r[15]=GR_SCALE;
  return Mat4x4Equ(m,Mat4x4MulMat4x4Equ(r2,r,m));
}
static I64 *Mat4x4RotY(I64 *m,F64 theta)
{//Rot matrix about Y axis. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  F64 my_cos=Cos(theta)*GR_SCALE,my_sin=Sin(theta)*GR_SCALE;
  I64 r[16],r2[16];
  MemSet(r,0,sizeof(r));
  r[0]=my_cos;
  r[10]=my_cos;
  r[8]=-my_sin;
  r[2]=my_sin;
  r[5]=GR_SCALE;
  r[15]=GR_SCALE;
  return Mat4x4Equ(m,Mat4x4MulMat4x4Equ(r2,r,m));
}
static I64 *Mat4x4RotZ(I64 *m,F64 theta)
{//Rot matrix about Z axis. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  F64 my_cos=Cos(theta)*GR_SCALE,my_sin=Sin(theta)*GR_SCALE;
  I64 r[16],r2[16];
  MemSet(r,0,sizeof(r));
  r[0]=my_cos;
  r[5]=my_cos;
  r[4]=my_sin;
  r[1]=-my_sin;
  r[10]=GR_SCALE;
  r[15]=GR_SCALE;
  return Mat4x4Equ(m,Mat4x4MulMat4x4Equ(r2,r,m));
}
static I64 *Mat4x4Scale(I64 *m,F64 s)
{//Scale 4x4 matrix by value.
  I64 i;
  for (i=0;i<16;i++)
    m[i]*=s;
  return m;
}
static I64 *Mat4x4TranslationEqu(I64 *r,I64 x,I64 y,I64 z)
{//Set translation values in 4x4 matrix. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  r[0*4+3]=((U64)x)<<32;
  r[1*4+3]=((U64)y)<<32;
  r[2*4+3]=((U64)z)<<32;
  r[3*4+3]=GR_SCALE;
  return r;
}
static I64 *Mat4x4TranslationAdd(I64 *r,I64 x,I64 y,I64 z)
{//Add translation to 4x4 matrix. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  r[0*4+3]+=((U64)x)<<32;
  r[1*4+3]+=((U64)y)<<32;
  r[2*4+3]+=((U64)z)<<32;
  r[3*4+3]=GR_SCALE;
  return r;
}
static F64 D3I32Dist(CD3I32 *p1,CD3I32 *p2)
{//Distance
  return Sqrt(SqrI64(p1->x-p2->x)+SqrI64(p1->y-p2->y)+SqrI64(p1->z-p2->z));
}
static I64 D3I32DistSqr(CD3I32 *p1,CD3I32 *p2)
{//Distance Squared
  return SqrI64(p1->x-p2->x)+SqrI64(p1->y-p2->y)+SqrI64(p1->z-p2->z);
}
static F64 D3I32Norm(CD3I32 *p)
{//Norm
  return Sqrt(SqrI64(p->x)+SqrI64(p->y)+SqrI64(p->z));
}
static I64 D3I32NormSqr(CD3I32 *p)
{//Norm Squared
  return SqrI64(p->x)+SqrI64(p->y)+SqrI64(p->z);
}
