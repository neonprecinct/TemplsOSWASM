
static void blendMesh(GXPoint *pr, GXPoint *p0, GXPoint *p1, int count, double t) {
  I64 i,t1=GR_SCALE*t,t0=4294967296LL-t1;
for (i=0;i<count;i++) {
	  pr[i].x=(I64)((U64)(I64)p0[i].x*t0+(U64)(I64)p1[i].x*t1)>>32;
	  pr[i].y=(I64)((U64)(I64)p0[i].y*t0+(U64)(I64)p1[i].y*t1)>>32;
	  pr[i].z=(I64)((U64)(I64)p0[i].z*t0+(U64)(I64)p1[i].z*t1)>>32;
	}
	
}
static void rotateMesh(GXPoint *p,I64 *r,int count) {
  I64 i,x,y,z;
for (i=0;i<count;i++,p++) {
	    x=p->x; y=p->y; z=p->z;
	    Mat4x4MulXYZ(r,&x,&y,&z);
	    p->x=x;
	    p->y=y;
	    p->z=z;
	  }
	  
}
