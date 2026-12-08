import { addDistrict, addLootChests, addBananaRanger } from "./breakwater_district.mjs";

export function addBreakwaterProps({mesh,vertex,box,tube,tri,norm,renderedGround,materials}){
 const {sin,cos,PI}=Math;
 const dark=[.041,.058,.070],cream=[.90,.84,.64],gold=[1,.56,.080];

 function prop(name,origin,yaw,scale=1){
  const c=cos(yaw),s=sin(yaw);
  const rotate=([x,y,z])=>[x*c+z*s,y,-x*s+z*c];
  const world=p=>rotate(p).map((v,i)=>origin[i]+v*scale);
  const part=id=>mesh(name,materials[id],true);
  function paint(id,color,draw){
   const g=part(id),start=g.c.length;
   draw(g);
   for(let i=start;i<g.c.length;i+=4)for(let j=0;j<3;j++)g.c[i+j]=color[j];
  }
  return {
   world,
   block(p,dimensions,color,id="armor"){
    paint(id,color,g=>box(g,...world(p),...dimensions.map(v=>v*scale),yaw));
   },
   rod(a,b,r0,r1,color,id="armor",sides=10){
    paint(id,color,g=>tube(g,world(a),world(b),r0*scale,r1*scale,sides));
   },
   fringe(a,b,c,color){
    const shade=[...color,1];
    tri(part("canvas"),world(a),world(b),world(c),[shade,shade,shade]);
   },
   // The rings describe an oval shell. The surface normal includes the slope
   // between adjacent rings so seams can change color without faceted lighting.
   shell(rings,sides,color,id="canvas"){
    const g=part(id);
    function sample(j,i,rgb){
     const [x,y,z,rx,rz]=rings[j],a=i/sides*2*PI;
     const lo=rings[Math.max(0,j-1)],hi=rings[Math.min(rings.length-1,j+1)],dy=hi[1]-lo[1];
     const ca=cos(a),sa=sin(a);
     const dx=hi[0]-lo[0]+(hi[3]-lo[3])*ca,dz=hi[2]-lo[2]+(hi[4]-lo[4])*sa;
     const nx=rz*ca,nz=rx*sa;
     const normal=norm([dy*nx,-dx*nx-dz*nz,dy*nz]);
     return vertex(g,world([x+rx*ca,y,z+rz*sa]),rotate(normal),[i/sides,j/(rings.length-1)],[...rgb,1]);
    }
    for(let j=0;j<rings.length-1;j++)for(let i=0;i<sides;i++){
     const rgb=color(j,i),a=sample(j,i,rgb),b=sample(j+1,i,rgb),c=sample(j+1,i+1,rgb),d=sample(j,i+1,rgb);
     g.i.push(a,b,c,a,c,d);
    }
   }
  };
 }

 const llamaX=.8,llamaZ=11.8,llamaScale=1.23;
 const llama=prop("Festival loot llama",[llamaX,renderedGround(llamaX,llamaZ),llamaZ],1.42,llamaScale);
 const coral=[.88,.10,.26],violet=[.40,.095,.66],mint=[.060,.77,.57],ink=[.12,.13,.34];
 const papers=[violet,coral,mint,gold,coral,mint];
 const tissue=(row,sector)=>papers[(row+Math.floor(sector/4))%papers.length];
 llama.shell([
  [0,.73,-.29,.14,.38],[0,.84,-.29,.37,.69],[0,.98,-.29,.48,.83],
  [0,1.13,-.29,.49,.86],[0,1.27,-.29,.44,.77],[0,1.40,-.29,.33,.64],[0,1.46,-.29,.015,.015]
 ],16,tissue);
 llama.shell([
  [0,1.09,.29,.21,.24],[0,1.27,.39,.30,.30],[0,1.44,.47,.26,.25],
  [0,1.62,.54,.21,.22],[0,1.78,.61,.19,.20],[0,1.97,.64,.17,.18]
 ],12,(row)=>papers[(row+2)%papers.length]);
 llama.shell([
  [0,1.87,.69,.12,.20],[0,1.94,.77,.26,.31],[0,2.06,.76,.27,.32],
  [0,2.17,.71,.23,.26],[0,2.25,.68,.025,.025]
 ],16,(row)=>[violet,mint,mint,coral][row]);
 llama.block([0,2.004,1.045],[.35,.175,.275],cream);
 llama.block([0,2.016,1.186],[.18,.05,.03],ink);
 for(const side of [-1,1]){
  const x=side*.158;
  llama.rod([x,2.10,.63],[side*.226,2.56,.55],.095,.041,coral,"canvas",7);
  llama.rod([x+side*.032,2.19,.704],[side*.226,2.50,.587],.047,.018,gold,"canvas",6);
  llama.rod([side*.206,2.059,.839],[side*.267,2.059,.839],.074,.071,cream);
  llama.rod([side*.263,2.059,.849],[side*.275,2.059,.849],.035,.031,dark);
  for(const z of [-.87,.31]){
   const [footX,base,footZ]=llama.world([side*.293,0,z]);
   const slope=(renderedGround(footX,footZ)-base)/llamaScale;
   llama.shell([
    [side*.293,.002+slope,z,.117,.13],[side*.293,.16+slope,z,.117,.13],
    [side*.266,.34,z,.096,.12],[side*.266,.60,z,.102,.12],[side*.268,.91,z,.133,.14]
   ],8,(row)=>[ink,mint,coral,violet][row]);
  }
  for(let row=0;row<3;row++)for(let i=0;i<8;i++){
   const z=-.88+i*.169,y=.93+row*.126,x=side*(.45-.025*Math.abs(i-3.5));
   llama.fringe([x,y,z],[x,y,z+.154],[x+side*.045,y-.104,z+.060],papers[(row+i)%papers.length]);
  }
  // Fringed paper hangs below the gift pack.
  llama.block([side*.423,1.247,-.28],[.246,.534,.699],ink);
  llama.block([side*.553,1.285,-.28],[.035,.370,.567],violet);
  llama.block([side*.576,1.29,-.28],[.030,.393,.107],gold);
  llama.block([side*.577,1.29,-.28],[.031,.095,.568],gold);
 }
 llama.block([0,1.458,-.28],[.914,.13,.67],ink);
 llama.block([0,1.538,-.28],[.926,.052,.105],gold);
 llama.rod([0,1.257,-.98],[-.013,1.39,-1.23],.092,.061,coral,"canvas");
 llama.rod([-.013,1.39,-1.23],[.015,1.24,-1.42],.067,.038,gold,"canvas");

 const bus=prop("Skyline battle bus",[12,14.90,-25],1.60);
 const teal=[.034,.48,.46],navy=[.039,.115,.158],glass=[.10,.29,.41];
 const red=[.81,.113,.066],orange=[.96,.31,.073],rubber=[.035,.040,.043],silver=[.56,.61,.66];
 bus.block([0,.83,0],[2.64,.62,10.45],navy);
 bus.block([0,1.68,-.22],[2.73,1.46,10.05],teal);
 bus.block([0,2.66,-.48],[2.68,1.36,9.44],cream);
 bus.block([0,3.39,-.46],[2.83,.22,9.63],red);
 bus.block([0,3.54,-.58],[2.46,.13,9.03],cream);
 bus.block([0,1.7,4.30],[2.74,1.38,1.55],cream);
 bus.block([0,2.00,4.81],[2.48,.36,.82],teal);
 bus.block([0,.88,5.13],[2.88,.255,.37],silver,"polished");
 bus.block([0,.91,-5.37],[2.91,.24,.37],silver,"polished");
 bus.block([0,1.38,5.102],[1.48,.48,.078],dark);
 for(let i=-4;i<=4;i++)bus.block([i*.153,1.38,5.147],[.059,.40,.024],silver,"polished");
 for(const side of [-1,1]){
  const x=side*1.368;
  bus.block([x,1.89,-.23],[.085,.22,10.03],red);
  bus.block([x,1.35,-.2],[.062,.086,10.12],cream);
  for(let i=0;i<8;i++){
   const z=-4.63+i*1.13;
   bus.block([x,2.70,z],[.071,1.00,1.03],navy);
   bus.block([side*1.419,2.70,z],[.045,.86,.89],glass,"visor");
   bus.block([side*1.445,2.40,z],[.018,.061,.84],[.34,.53,.60],"visor");
  }
  bus.block([side*.66,2.74,4.271],[1.19,.94,.10],navy);
  bus.block([side*.66,2.75,4.351],[1.065,.80,.069],glass,"visor");
  bus.block([side*.99,1.46,5.12],[.37,.31,.081],gold);
  bus.block([side*1.08,1.91,-5.265],[.20,.28,.073],red);
  bus.rod([side*1.26,2.64,4.17],[side*1.70,2.56,4.34],.051,.051,dark);
  bus.block([side*1.71,2.59,4.34],[.114,.31,.24],navy);
  for(const z of [-3.15,3.12]){
   bus.rod([side*1.02,.72,z],[side*1.56,.72,z],.71,.71,rubber,"armor",20);
   bus.rod([side*1.54,.72,z],[side*1.60,.72,z],.43,.43,navy,"armor",16);
   bus.rod([side*1.59,.72,z],[side*1.65,.72,z],.30,.30,silver,"polished",14);
  }
  bus.rod([side*1.14,3.57,-3.7],[side*1.14,3.57,3.41],.082,.082,navy);
  for(const end of [-1,1]){
   bus.rod([side*1.14,3.54,end*3.54],[side*.91,4.55,end*2.74],.087,.072,navy);
   bus.rod([side*.91,4.55,end*2.74],[side*.72,7.03,end*.82],.056,.056,silver);
  }
 }
 bus.block([0,3.82,-.21],[1.74,.50,2.32],navy);
 bus.block([0,4.14,-.21],[1.49,.17,1.78],teal);
 for(const z of [-2.78,2.78]){
  bus.rod([-1.04,4.49,z],[1.04,4.49,z],.071,.071,silver);
 }
 bus.rod([0,6.86,0],[0,7.23,0],1.24,1.19,navy,"armor",20);
 bus.rod([0,7.21,0],[0,7.45,0],1.18,1.10,gold,"armor",20);

 const envelope=[
  [0,7.4,0,1.08,1.20],[0,7.9,0,1.30,1.44],[0,8.5,0,1.85,2.05],
  [.04,9.45,-.08,2.98,3.25],[.10,10.55,-.18,4.13,4.50],
  [.16,11.8,-.29,4.92,5.33],[.23,13.0,-.42,5.12,5.55],
  [.27,14.13,-.54,4.78,5.14],[.35,15.08,-.64,3.96,4.28],
  [.41,15.87,-.73,2.97,3.24],[.47,16.54,-.80,1.72,1.86],[.51,16.94,-.84,.04,.05]
 ];
 bus.shell(envelope,40,(row,sector)=>{
  const panel=Math.floor(sector/5),edge=sector%5===0;
  if(edge)return row===4||row===7?cream:[.76,.22,.065];
  if(row===4||row===7)return panel%3===0?cream:gold;
  return [red,orange,orange,red,gold,red,orange,red][panel];
 });
 addDistrict(prop);
 addLootChests(prop,renderedGround);
 addBananaRanger(prop,renderedGround);
}
