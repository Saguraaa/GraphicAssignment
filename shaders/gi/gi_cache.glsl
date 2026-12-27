// Cache the direct diffuse exitance of secondary vertices. This never stores
// light already multiplied by the receiving surface, and never feeds a cell
// back into itself. The two buffers have disjoint read and write lifetimes.
struct Cell { uint key,r,g,b,count; };
layout(std430,binding=5) readonly buffer PreviousCells { Cell previousCells[]; };
layout(std430,binding=6) buffer CurrentCells { Cell currentCells[]; };

uint surfaceKey(Scatter s,int object) {
    float stepSize=s.layer==1 ? .052 : .18;
    uvec3 p=uvec3(ivec3(floor(s.P/stepSize)));
    vec3 a=abs(s.N);
    int axis=a.x>a.y ? (a.x>a.z ? 0 : 2) : (a.y>a.z ? 1 : 2);
    uint side=uint(axis)*2u+uint(s.N[axis]>0.);
    return max(1u,hash32(p.x*1597334677u^p.y*3812015801u^p.z*2798796415u^side^uint(object+3)*13u));
}
vec3 cachedOutgoing(Scatter s,int object,inout uint seed) {
    uint key=surfaceKey(s,object);
    uint i=key&uint(currentCells.length()-1);
    vec3 v=outgoing(s,seed);
    uint old=atomicCompSwap(currentCells[i].key,0u,key);
    if(old==0u || old==key) {
        uvec3 encoded=uvec3(clamp(v*4096.+.5,0.,65535.));
        atomicAdd(currentCells[i].r,encoded.r);
        atomicAdd(currentCells[i].g,encoded.g);
        atomicAdd(currentCells[i].b,encoded.b);
        atomicAdd(currentCells[i].count,1u);
    }
    if(canReuse && previousCells[i].key==key) {
        Cell c=previousCells[i];
        if(c.count>0u) {
            vec3 cached=vec3(c.r,c.g,c.b)/(4096.*float(c.count));
            v=mix(v,cached,min(.65,float(c.count)/(float(c.count)+2.)));
        }
    }
    return v;
}
