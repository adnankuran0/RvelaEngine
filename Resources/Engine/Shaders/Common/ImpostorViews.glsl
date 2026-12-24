// Full sphere octahedral layout. Keep each view in its own array slice for mip isolation.
uniform int u_ViewGrid;
vec2 octSign(vec2 v)
{
    return mix(vec2(-1), vec2(1), greaterThanEqual(v, vec2(0)));
}

vec2 impostorGrid(vec3 dir)
{
    vec3 v = dir.xzy / dot(abs(dir), vec3(1));
    vec2 p = v.z < 0.0 ? (1.0 - abs(v.yx)) * octSign(v.xy) : v.xy;
    return (p + 1.0) * (0.5 * float(u_ViewGrid)) - 0.5;
}

int impostorSlice(ivec2 cell)
{
    // Across each octahedron edge the other coordinate runs backwards.
    int last = u_ViewGrid - 1;
    if (cell.x < 0 || cell.x > last)
        cell = ivec2(clamp(cell.x, 0, last), last - cell.y);
    if (cell.y < 0 || cell.y > last)
        cell = ivec2(last - cell.x, clamp(cell.y, 0, last));
    return cell.y * u_ViewGrid + cell.x;
}

mat3 impostorBasis(int slice)
{
    vec2 p = (vec2(slice % u_ViewGrid, slice / u_ViewGrid) + 0.5) * (2.0 / float(u_ViewGrid)) - 1.0;
    vec3 v = vec3(p.x, 1.0 - abs(p.x) - abs(p.y), p.y);
    v.xz -= octSign(p) * max(-v.y, 0.0);
    v = normalize(v);
    vec3 right = normalize(cross(vec3(0,1,0), v));
    return mat3(right, cross(v, right), v);
}
