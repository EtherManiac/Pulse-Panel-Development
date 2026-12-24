FeatureScript 3149;
import(path : "onshape/std/common.fs", version : "3149.0");

// Numerical profile coordinates are millimeters. All dimensions come from the Part Studio.
const mm = millimeter;
const up = vector(0,0,1);
const right = vector(1,0,0);
const front = vector(0,1,0);
const sand = color(210/255,180/255,140/255);
const milk = color(250/255,249/255,246/255);
const gold = color(244/255,196/255,48/255);
function dim(c, key) { return getVariable(c,key) / mm; }
function solid(i) { return qBodyType(qCreatedBy(i, EntityType.BODY),BodyType.SOLID); }
function dress(c,q,n,col)
{
    setProperty(c, {"entities":q,"propertyType":PropertyType.NAME,"value":n});
    setProperty(c, {"entities":q,"propertyType":PropertyType.APPEARANCE,"value":col});
}
function discard(c,i,q) { opDeleteBodies(c,i,{"entities":q}); }
function turn(c,i,p,pts)
{
    // Axial section drawn from the rotation axis outwards, in local R,Z.
    var sk = newSketchOnPlane(c,i+"section",{"sketchPlane":plane(p,-front,right)});
    var path = [];
    for (var v in pts) { path = append(path, vector(v[0],v[1])*mm); }
    skPolyline(sk,"outline",{"points":append(path,path[0])});
    skSolve(sk);
    opRevolve(c,i+"spin",{"entities":qSketchRegion(i+"section"),"axis":line(p,up),"angleForward":360*degree});
    discard(c,i+"clean",qCreatedBy(i+"section",EntityType.BODY));
    return solid(i+"spin");
}
function ring(c,i,q,p,n)
{
    var moves = [];
    var labels = [];
    for(var j=1;j<n;j+=1)
    {
        moves=append(moves,rotationAround(line(p,up),j*360*degree/n));
        labels=append(labels,"repeat"~j);
    }
    opPattern(c,i,{"entities":q,"transforms":moves,"instanceNames":labels});
    return qUnion([q,solid(i)]);
}
function cut(c,i,body,tools,keep)
{
    opBoolean(c,i,{"targets":body,"tools":tools,"operationType":BooleanOperationType.SUBTRACTION,"keepTools":keep});
}
function pull(c,i,skid,d,h)
{
    opExtrude(c,i+"pull",{"entities":qSketchRegion(skid),"direction":d,"endBound":BoundingType.BLIND,"endDepth":h*mm});
    discard(c,i+"clean",qCreatedBy(skid,EntityType.BODY));
    return solid(i+"pull");
}

// One master recipe feeds the three assembled positions.
function insertDaisy(c,i,p,letter)
{
    const z=dim(c,"baseThickness");
    const top=z+dim(c,"diskThickness");
    const r=dim(c,"diskDiameter")/2;
    const tip=dim(c,"daisyDiameter")/2;
    const hub=dim(c,"daisyCenterDiameter")/2;
    const depth=dim(c,"colorDepth");
    const count=getVariable(c,"petalCount");
    const blank=turn(c,i+"blank",p,[[0,z],[r-0.45,z],[r,z+0.45],[r,top],[0,top]]);
    const inlay=p+up*(top-depth)*mm;
    fCylinder(c,i+"sun",{"bottomCenter":inlay,"topCenter":p+up*top*mm,"radius":hub*mm});
    const sun=solid(i+"sun");
    var sk=newSketchOnPlane(c,i+"petal",{"sketchPlane":plane(inlay,up,right)});
    const root=hub+1.2;
    const scale=(tip-root)/31.1;
    var points=[];
    for(var xy in [[0,0],[0.65,1.45],[2.5,2.25],[7.5,3.44],[14,4.92],[20.8,6.08],[25,6.08],[28.6,4.86],[30.5,2.68],[31.1,0],[30.5,-2.68],[28.6,-4.86],[25,-6.08],[20.8,-6.08],[14,-4.92],[7.5,-3.44],[2.5,-2.25],[0.65,-1.45],[0,0]])
    {
        points=append(points,vector(root+xy[0]*scale,xy[1]*scale*12/count)*mm);
    }
    skFitSpline(sk,"silk",{"points":points});
    skSolve(sk);
    const seed=pull(c,i+"white",i+"petal",up,depth);
    const petals=ring(c,i+"corolla",seed,p,count);
    cut(c,i+"pockets",blank,qUnion([petals,sun]),true);
    dress(c,blank,letter~" - Disk - Tan",sand);
    dress(c,sun,letter~" - Disk - Yellow",gold);
    setProperty(c,{"entities":petals,"propertyType":PropertyType.APPEARANCE,"value":milk});
    opCreateCompositePart(c,i+"porcelain",{"bodies":petals,"closed":true});
    dress(c,qCreatedBy(i+"porcelain",EntityType.BODY),letter~" - Disk - White",milk);
}
annotation { "Feature Type Name" : "Daisy disk trio" }
export const daisyDisk = defineFeature(function(context is Context, id is Id, definition is map)
precondition {}
{
    insertDaisy(context,id+"a",-140*mm*right,"A");
    insertDaisy(context,id+"b",vector(0,0,0)*mm,"B");
    insertDaisy(context,id+"c",140*mm*right,"C");
});

function unite(c,i,qs)
{
    opBoolean(c,i,{"tools":qUnion(qs),"operationType":BooleanOperationType.UNION});
}
function edgeBlend(c,i,b,p,r)
{
    opFillet(c,i,{"entities":qIntersectsPlane(qOwnedByBody(b,EntityType.EDGE),plane(p,up)),"radius":r*mm});
}
function loftPair(c,i,a,b)
{
    opLoft(c,i+"loft",{"profileSubqueries":[qSketchRegion(a),qSketchRegion(b)],"bodyType":ToolBodyType.SOLID});
    discard(c,i+"profiles",qUnion([qCreatedBy(a,EntityType.BODY),qCreatedBy(b,EntityType.BODY)]));
    return solid(i+"loft");
}
function wave(c,i,p,r,amp,n)
{
    var sk=newSketchOnPlane(c,i,{"sketchPlane":plane(p,up,right)});
    var pts=[];
    for(var k=0;k<8*n;k+=1)
    {
        const a=k*360*degree/(8*n);
        pts=append(pts,(r+amp*cos(n*a))*vector(cos(a),sin(a))*mm);
    }
    skFitSpline(sk,"lobes",{"points":append(pts,pts[0])});
    skSolve(sk);
}
function envelope(c,i,p,r1,r2,z1,z2,amp,n)
{
    wave(c,i+"low",p+up*z1*mm,r1,amp,n);
    wave(c,i+"high",p+up*z2*mm,r2,amp,n);
    return loftPair(c,i+"skin",i+"low",i+"high");
}
// Rounded seat contacts, full projection near floor then fade out at the disk top.
function seating(c,i,p,b,r,h)
{
    const base=dim(c,"baseThickness");
    const t=dim(c,"diskThickness");
    const reach=dim(c,"ribProjection");
    const bore=turn(c,i+"bore",p,[[0,-1],[5.95,-1],[5.95,0],[5.5,0.45],[5.5,base],[r,base],[r,h-0.65],[r+0.65,h],[r+0.65,h+1],[0,h+1]]);
    cut(c,i+"clearance",b,bore,false);
    const radius=2.5;
    const a=p+(r+radius-reach)*mm*right;
    const low=a+(base+0.50*t)*mm*up;
    const high=a+(base+t)*mm*up+(reach+0.015)*mm*right;
    fCylinder(c,i+"contact",{"bottomCenter":a+(base-0.2)*mm*up,"topCenter":low,"radius":radius*mm});
    var s0=newSketchOnPlane(c,i+"start",{"sketchPlane":plane(low,up,right)});
    skCircle(s0,"pad",{"center":vector(0,0)*mm,"radius":radius*mm});
    skSolve(s0);
    var s1=newSketchOnPlane(c,i+"end",{"sketchPlane":plane(high,up,right)});
    skCircle(s1,"pad",{"center":vector(0,0)*mm,"radius":radius*mm});
    skSolve(s1);
    const lead=loftPair(c,i+"ramp",i+"start",i+"end");
    const pad=solid(i+"contact");
    unite(c,i+"rib",[pad,lead]);
    const pads=ring(c,i+"grips",pad,p,4);
    unite(c,i+"join",[b,pads]);
}
function parameters(c)
{
    const r=dim(c,"innerDiameter")/2;
    const w=max(9.5,dim(c,"minimumWall")+dim(c,"decorationDepth")+3.5);
    return {"r":r,"outer":r+w,"h":dim(c,"bodyHeight"),"round":dim(c,"edgeRadius"),"relief":dim(c,"decorationDepth")};
}

function sprig(c,i,p,d,b)
{
    var pair=[];
    for(var sign in [-1,1])
    {
        const j=i+("leaf"~(sign+1));
        // A leaf on each flank, rooted low and bending toward the light.
        const normal=normalize(right+0.34*sign*front+0.11*up);
        const tangent=normalize(front-0.34*sign*right);
        const base=p+((d.outer+1.72)*right+sign*3.45*front+up*9.8)*mm;
        const sk=newSketchOnPlane(c,j+"drawing",{"sketchPlane":plane(base-d.relief*mm*normal,normal,tangent)});
        var pts=[];
        for(var uv in [[-2.35,-5.25],[-2.68,-4.75],[-2.56,-1.5],[-1.42,1.35],[0.4,3.26],[2.95,4.98],[3.42,4.66],[3.04,1.52],[1.68,-1.64],[-0.48,-3.98],[-2.35,-5.25]])
        {
            pts=append(pts,vector(sign*uv[0],uv[1])*mm);
        }
        skFitSpline(sk,"leaf",{"points":pts});
        skSolve(sk);
        pair=append(pair,pull(c,j+"stamp",j+"drawing",normal,4));
    }
    const leaves=ring(c,i+"garland",qUnion(pair),p,14);
    cut(c,i+"carve",b,leaves,false);
}

annotation { "Feature Type Name" : "Daisy Meadow" }
export const meadow = defineFeature(function(context is Context, id is Id, definition is map)
precondition {}
{
    const c=context;
    const p=-140*mm*right;
    const d=parameters(c);
    const b=envelope(c,id+"bowl",p,d.outer+1.6,d.outer-0.6,0,d.h,1.85,14);
    edgeBlend(c,id+"heel",b,p,0.55);
    edgeBlend(c,id+"lip",b,p+up*d.h*mm,d.round);
    sprig(c,id+"leaves",p,d,b);
    seating(c,id+"seat",p,b,d.r,d.h);
    dress(c,b,"A - Body - Tan",sand);
});

annotation { "Feature Type Name" : "Modern Fluted" }
export const fluted = defineFeature(function(context is Context, id is Id, definition is map)
precondition {}
{
    const c=context;
    const p=vector(0,0,0)*mm;
    const d=parameters(c);
    const a=d.outer-1.1;
    const h=d.h;
    const b=envelope(c,id+"ridges",p,a,a+1.1,1.8,h-2.1,1.05,32);
    const foot=turn(c,id+"foot",p,[[0,0],[a-1.05,0],[a-0.65,0.4],[a-0.65,0.75],[a+0.40,1.8],[a+0.40,2.15],[a-1.3,3.85],[0,3.85]]);
    edgeBlend(c,id+"toes",b,p+1.8*up*mm,0.72);
    const rim=turn(c,id+"crown",p,[[0,h-5],[a-0.55,h-5],[a+2.25,h-2.15],[a+2.25,h],[0,h]]);
    edgeBlend(c,id+"lip",rim,p+h*up*mm,d.round);
    unite(c,id+"frame",[b,foot,rim]);
    seating(c,id+"seat",p,b,d.r,h);
    dress(c,b,"B - Body - Tan",sand);
});

function cell(c,i,p,d)
{
    const sk=newSketchOnPlane(c,i+"hex",{"sketchPlane":plane(p,right,front)});
    var pts=[];
    for (var k=0;k<6;k+=1)
    {
        const a=(30+k*60)*degree;
        pts=append(pts,4.06*mm*vector(cos(a),sin(a)));
    }
    skPolyline(sk,"honey",{"points":append(pts,pts[0])});
    skSolve(sk);
    const slope=normalize(right+1.08*up);
    const q=pull(c,i+"form",i+"hex",slope,4.4);
    opFillet(c,i+"soft",{"entities":qParallelEdges(qOwnedByBody(q,EntityType.EDGE),slope),"radius":0.45*mm});
    return q;
}
annotation { "Feature Type Name" : "Geometric Honeycomb" }
export const honeycomb = defineFeature(function(context is Context, id is Id, definition is map)
precondition {}
{
    const c=context;
    const p=140*mm*right;
    const d=parameters(c);
    const r=d.outer+0.5;
    const h=d.h;
    const b=turn(c,id+"drum",p,[[0,0],[r-1.55,0],[r-1.2,0.35],[r-1.2,0.8],[r,2.05],[r,h],[0,h]]);
    edgeBlend(c,id+"lip",b,p+h*up*mm,d.round);
    const reach=min(d.relief,1.6);
    const z=h/2-1.08*reach;
    const seed=p+(r-reach)*mm*right;
    const low=cell(c,id+"low",seed+(z-3.53)*mm*up,d);
    const high=cell(c,id+"high",seed+(z+3.53)*mm*up,d);
    opTransform(c,id+"offset",{"bodies":high,"transform":rotationAround(line(p,up),4.5*degree)});
    const stamps=ring(c,id+"lattice",qUnion([low,high]),p,40);
    cut(c,id+"carve",b,stamps,false);
    seating(c,id+"seat",p,b,d.r,h);
    dress(c,b,"C - Body - Tan",sand);
});

