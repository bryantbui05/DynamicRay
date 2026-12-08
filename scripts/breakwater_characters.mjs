// Original outfits and staging for the three Breakwater Basin cast members.
export function addBreakwaterCharacters({mesh,vertex,box,sub,cross,norm,mix,renderedGround,materials}){
 const {sin,cos,PI}=Math;
 const dark=[.026,.035,.048],sole=[.043,.047,.052],buckle=[.69,.72,.67];
 const jettyDeck=()=>1.365,stationDeck=()=>6.055;

 function character({name,x,z,height,yaw,scale,outfit,feet,arms,headgear}){
  const base=height(x,z),c=cos(yaw),s=sin(yaw);
  const rotate=([u,v,w])=>[c*u+s*w,v,-s*u+c*w];
  const world=p=>rotate(p).map((v,i)=>v*scale+[x,base,z][i]);
  const material=id=>mesh(name,materials[id],true);

  function rounded(center,radii,color,id="canvas",axis=[0,1,0]){
   const g=material(id),start=g.v.length/3,slices=14,bands=9;
   const right=norm(cross(axis,Math.abs(axis[2])>.90?[1,0,0]:[0,0,1]));
   const front=cross(right,axis);
   const orient=([u,v,w])=>right.map((d,i)=>u*d+v*axis[i]+w*front[i]);
   for(let j=0;j<=bands;j++){
    const latitude=(j/bands-.5)*PI;
    for(let i=0;i<=slices;i++){
     const longitude=i/slices*2*PI;
     const radial=[cos(latitude)*cos(longitude),sin(latitude),cos(latitude)*sin(longitude)];
     const point=orient(radial.map((a,k)=>a*radii[k])).map((v,k)=>v+center[k]);
     const normal=orient(norm(radial.map((a,k)=>a/radii[k])));
     const shade=.88+.12*j/bands;
     vertex(g,world(point),rotate(normal),[i/slices,j/bands],[...color.map(v=>v*shade),1]);
    }
   }
   for(let j=0;j<bands;j++)for(let i=0;i<slices;i++){
    const a=start+j*(slices+1)+i,b=a+slices+1;
    g.i.push(a,a+1,b,b,a+1,b+1);
   }
  }

  function limb(from,to,width,depth,color,id="canvas",overlap=.063){
   const delta=sub(to,from),center=from.map((p,i)=>p+delta[i]*.5);
   rounded(center,[width,Math.hypot(...delta)*.5+overlap,depth],color,id,norm(delta));
  }
  function strap(from,to,r,color,id="canvas"){
   limb(from,to,r,r,color,id,r*.65);
  }
  function plate(center,size,color,id="armor"){
   const g=material(id),start=g.c.length;
   box(g,...world(center),...size.map(v=>v*scale),yaw);
   for(let i=start;i<g.c.length;i+=4)for(let j=0;j<3;j++)g.c[i+j]=color[j];
  }

  rounded([0,1.06,0],[.287,.194,.171],outfit.pants);
  rounded([0,1.49,0],[.331,.352,.188],outfit.jacket);
  rounded([0,1.52,.143],[.257,.234,.075],outfit.chest,"armor");
  rounded([0,1.80,0],[.142,.083,.126],outfit.accent);
  rounded([0,1.115,0],[.291,.052,.178],dark);
  plate([0,1.114,.182],[.115,.077,.04],buckle);
  plate([-.226,1.09,.103],[.101,.17,.098],outfit.accent);
  plate([.231,1.073,.091],[.112,.15,.108],outfit.chest);
  rounded([0,1.495,-.19],[.258,.265,.126],outfit.chest,"armor");
  plate([0,1.495,-.31],[.255,.238,.04],dark);

  for(const side of [-1,1]){
   strap([side*.208,1.7,.119],[side*.151,1.24,.171],.026,dark);
   plate([side*.122,1.515,.217],[.113,.045,.025],outfit.accent);
   rounded([side*.205,1.51,-.266],[.069,.183,.071],outfit.accent,"armor");

   const i=side<0?0:1,[fx,fz]=feet[i];
   const [footX,,footZ]=world([fx,0,fz]),ground=(height(footX,footZ)-base)/scale;
   const hip=[side*.145,1.085,0];
   const knee=[mix(hip[0],fx,.55),.535+ground*.5,fz*.55+.042];
   const ankle=[fx,.15+ground,fz];
   limb(hip,knee,.132,.135,outfit.pants);
   limb(knee,ankle,.101,.100,outfit.pants);
   rounded([knee[0],knee[1],knee[2]+.075],[.112,.125,.058],outfit.chest,"armor");
   plate([fx,.041+ground,fz+.05],[.213,.080,.314],sole);
   rounded([fx,.126+ground,fz+.051],[.115,.105,.176],outfit.boots,"armor");
   plate([fx,.146+ground,fz+.15],[.164,.047,.086],outfit.accent);

   const shoulder=[side*.301,1.678,0],[elbow,wrist]=arms[i];
   rounded(shoulder,[.122,.131,.123],outfit.chest,"armor");
   limb(shoulder,elbow,.097,.098,outfit.jacket);
   limb(elbow,wrist,.077,.079,outfit.jacket);
   const cuff=wrist.map((v,k)=>mix(v,elbow[k],.20)),forearm=norm(sub(wrist,elbow));
   rounded(cuff,[.087,.053,.086],outfit.accent,"armor",forearm);
   rounded(wrist,[.066,.084,.068],outfit.gloves,"armor",forearm);
  }

  if(headgear==="helmet"){
   rounded([0,2.012,.012],[.224,.233,.203],outfit.chest,"armor");
   rounded([0,2.035,.145],[.189,.129,.103],outfit.accent,"armor");
   rounded([0,2.042,.177],[.168,.098,.093],outfit.lens,"visor");
   strap([-.123,2.08,.243],[.123,2.08,.243],.014,[.47,.86,.96],"visor");
   for(const side of [-1,1]){
    rounded([side*.218,2.007,.014],[.036,.083,.077],dark,"armor");
   }
   strap([.202,2.137,-.075],[.227,2.305,-.074],.014,outfit.accent,"armor");
   return;
  }

  rounded([0,2.012,.012],[.174,.211,.165],outfit.skin,"skin");
  rounded([0,2.119,-.015],[.186,.127,.163],outfit.hair,"skin");
  for(const side of [-1,1]){
   rounded([side*.169,2.006,.018],[.032,.066,.045],outfit.skin,"skin");
   rounded([side*.072,2.029,.157],[.031,.016,.012],[.87,.82,.71],"skin");
   rounded([side*.067,2.029,.169],[.013,.012,.008],dark,"skin");
   strap([side*.040,2.063,.163],[side*.097,2.071,.151],.012,outfit.hair,"skin");
  }
  rounded([0,2.004,.167],[.035,.049,.036],outfit.skin,"skin");
  strap([-.041,1.945,.155],[.041,1.945,.155],.008,[.17,.065,.051],"skin");
  if(headgear==="goggles"){
   rounded([0,2.095,.129],[.185,.055,.055],dark,"armor");
   for(const side of [-1,1]){
    rounded([side*.083,2.096,.178],[.061,.035,.036],outfit.lens,"visor");
   }
   strap([-.089,1.78,.128],[-.207,1.63,.200],.046,outfit.accent);
  }else{
   rounded([-.176,2.033,.010],[.045,.080,.064],outfit.chest,"armor");
   strap([-.188,2.024,.051],[-.103,1.976,.157],.013,outfit.accent,"armor");
   plate([0,1.409,.402],[.323,.056,.223],dark);
   plate([0,1.441,.402],[.276,.012,.183],outfit.lens,"visor");
  }
 }

 character({
  name:"Tide Runner",x:9.66,z:18.70,height:jettyDeck,yaw:.63,scale:1.10,headgear:"helmet",
  outfit:{jacket:[.033,.38,.57],pants:[.058,.115,.155],chest:[.79,.91,.88],accent:[1,.36,.038],
          boots:[.10,.23,.25],gloves:[.067,.115,.15],lens:[.024,.20,.30]},
  feet:[[-.20,.10],[.20,-.06]],
  arms:[[[-.49,1.81,.05],[-.45,2.15,.21]],[[.40,1.37,.025],[.39,1.13,.13]]]
 });
 character({
  name:"Ridge Scout",x:-4.65,z:11.38,height:renderedGround,yaw:.80,scale:1.08,headgear:"goggles",
  outfit:{jacket:[.73,.053,.065],pants:[.085,.104,.133],chest:[.21,.065,.082],accent:[1,.67,.055],
          boots:[.095,.075,.065],gloves:[.108,.071,.066],skin:[.53,.27,.147],hair:[.097,.037,.022],lens:[.24,.64,.83]},
  feet:[[-.21,.09],[.245,-.14]],
  arms:[[[-.41,1.39,.02],[-.29,1.245,.20]],[[.52,1.61,.24],[.73,1.68,.50]]]
 });
 character({
  name:"Relay Tech",x:25.68,z:-9.49,height:stationDeck,yaw:.40,scale:1.02,headgear:"headset",
  outfit:{jacket:[.42,.55,.074],pants:[.09,.10,.137],chest:[.27,.16,.40],accent:[.81,.94,.29],
          boots:[.076,.066,.105],gloves:[.102,.076,.133],skin:[.29,.131,.071],hair:[.042,.023,.018],lens:[.045,.62,.64]},
  feet:[[-.18,.04],[.22,-.07]],
  arms:[[[-.32,1.37,.19],[-.15,1.415,.41]],[[.33,1.35,.18],[.16,1.415,.41]]]
 });
}
