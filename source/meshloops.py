"""Inline the two V5.03 SPT_MESH vertex loops for single-element sprites."""


def lower(fn, save):
    interpolate = fn("Adam/Gr/GrSpritePlot", "SpriteInterpolate")
    body = interpolate.split("case SPT_MESH:")[1].split("break;")[0]
    body = body[body.index("for (i=") :].replace("tmpg0->mu.vertex_cnt", "count")
    # The two 32.32 products and sum must wrap exactly like i64 arithmetic.
    import re

    body = re.sub(r"(p[01]\[i\]\.\w)\*(t[01])", r"(U64)(I64)\1*\2", body)
    body = re.sub(r"=(\([^)]+(?:\)[^;]+)?)>>32;", r"=(I64)\1>>32;", body)
    rotate = (
        fn("Adam/Gr/SpriteEd", "SpriteTransformQue")
        .split("case SPT_MESH:")[1]
        .split("break;")[0]
    )
    rotate = rotate[rotate.index("for (i=") :].replace("tmpg->mu.vertex_cnt", "count")
    assert body.count(">>32;") == 3 and "Mat4x4MulXYZ" in rotate
    save(
        "meshloops",
        """
static void blendMesh(GXPoint *pr, GXPoint *p0, GXPoint *p1, int count, double t) {
  I64 i,t1=GR_SCALE*t,t0=4294967296LL-t1;
"""
        + body
        + """
}
static void rotateMesh(GXPoint *p,I64 *r,int count) {
  I64 i,x,y,z;
"""
        + rotate
        + "\n}\n",
    )
