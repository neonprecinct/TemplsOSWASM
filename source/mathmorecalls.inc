case 220:return EndianU16(a);
case 221:return EndianU32(a);
case 222:return EndianI64(a);
case 223:return BCnt(a);
case 224:return Note2Ona(a,b);
case 225:return (U64)a*(U64)a;
case 226:return (U64)a*(U64)a;
case 227:return (U64)a < (U64)b ? a : b;
case 228:return (U64)a > (U64)b ? a : b;
case 229:return (U64)b > (U64)c ? c : (U64)a < (U64)b ? b : (U64)a > (U64)c ? c : a;
case 230:return !!a;
case 231:return ToUpper((U8)a);
case 1510: {
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=0;} memcpy(dst,out,24);return a;
}
case 1511: {
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
F64 xyz[3]={realValue(b),realValue(c),realValue(d)};
for(int i=0;i<3;i++){
out[i]=xyz[i];} memcpy(dst,out,24);return a;
}
case 1512: {
F64 u[3];U8 *src_u=checked(b,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i];} memcpy(dst,out,24);return a;
}
case 1513: {
F64 u[3];U8 *src_u=checked(b,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(c,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]+v[i];} memcpy(dst,out,24);return a;
}
case 1514: {
F64 u[3];U8 *src_u=checked(b,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(c,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]-v[i];} memcpy(dst,out,24);return a;
}
case 1515: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(b,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]+v[i];} memcpy(dst,out,24);return a;
}
case 1516: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(b,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]-v[i];} memcpy(dst,out,24);return a;
}
case 1517: {
F64 u[3];U8 *src_u=checked(b,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(c,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
int j=(i+1)%3,k=(i+2)%3;
out[i]=u[j]*v[k]-u[k]*v[j];} memcpy(dst,out,24);return a;
}
case 1518: {
F64 u[3];U8 *src_u=checked(c,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]*realValue(b);} memcpy(dst,out,24);return a;
}
case 1519: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]*realValue(b);} memcpy(dst,out,24);return a;
}
case 1520: {
F64 u[3];U8 *src_u=checked(b,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]/realValue(c);} memcpy(dst,out,24);return a;
}
case 1521: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
for(int i=0;i<3;i++){
out[i]=u[i]/realValue(b);} memcpy(dst,out,24);return a;
}
case 1522: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;
F64 len=__builtin_sqrt(u[0]*u[0]+u[1]*u[1]+u[2]*u[2]);
for(int i=0;i<3;i++){
out[i]=len?u[i]/len:u[i];} memcpy(dst,out,24);return a;
}
case 1523: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 q=0;for(int i=0;i<3;i++)q+=u[i]*u[i];
return realBits(__builtin_sqrt(q));
}
case 1524: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 q=0;for(int i=0;i<3;i++)q+=u[i]*u[i];
return realBits(q);
}
case 1525: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(b,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 q=0;for(int i=0;i<3;i++)q+=u[i]*v[i];
return realBits(q);
}
case 1526: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(b,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 q=0;for(int i=0;i<3;i++)q+=(u[i]-v[i])*(u[i]-v[i]);
return realBits(__builtin_sqrt(q));
}
case 1527: {
F64 u[3];U8 *src_u=checked(a,24,0);
if(!src_u)return 0;memcpy(u,src_u,24);
F64 v[3];U8 *src_v=checked(b,24,0);
if(!src_v)return 0;memcpy(v,src_v,24);
F64 q=0;for(int i=0;i<3;i++)q+=(u[i]-v[i])*(u[i]-v[i]);
return realBits(q);
}
