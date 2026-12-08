export const districtSites=[
 {name:"Switchback House",x:-16,z:-6,grade:7.23,width:6.1,depth:5.8,floors:5,
  wall:[.53,.22,.15],rim:[.81,.64,.38],glass:[.16,.28,.35]},
 {name:"Glassworks Tower",x:-6,z:-13,grade:7.76,width:6.5,depth:6.2,floors:6,
  wall:[.10,.30,.34],rim:[.72,.82,.77],glass:[.072,.26,.41]},
 {name:"Beacon Offices",x:6,z:-10,grade:5.05,width:6.9,depth:5.6,floors:4,
  wall:[.61,.61,.47],rim:[.21,.38,.28],glass:[.13,.28,.33]}
];

const asphalt=[.084,.097,.099],concrete=[.43,.45,.39],steel=[.51,.58,.58];
const warmLight=[.72,.55,.27],darkFrame=[.057,.084,.101],gold=[.98,.56,.104];

export function addDistrict(prop){
 for(const [index,site] of districtSites.entries()){
  const {name,x,z,grade,width,depth,floors,wall,rim,glass}=site;
  const tower=prop(name,[x,grade,z],0);
  const storey=2.29,lobby=2.35,roof=lobby+floors*storey+.22;
  tower.block([0,.01,0],[width+1.6,.30,depth+1.62],concrete);
  tower.block([0,.165,depth/2+.39],[width+1.45,.035,.80],[.85,.87,.90],"wetStone");
  tower.block([0,lobby*.53,0],[width,2.27,depth],wall);
  tower.block([0,(roof+lobby)/2,0],[width-.38,roof-lobby,depth-.32],wall);
  tower.block([0,lobby+.015,0],[width+.19,.22,depth+.14],rim);
  tower.block([0,roof-.05,0],[width+.21,.36,depth+.21],rim);
  tower.block([0,roof+.13,0],[width-.12,.16,depth-.08],asphalt);

  // The recessed lobby and canopy face the lower trail.
  tower.block([0,1.18,depth/2+.033],[2.36,1.87,.12],darkFrame);
  for(const side of [-1,1]){
   tower.block([side*.57,1.2,depth/2+.11],[1.04,1.72,.062],glass,"visor");
   tower.block([side*.16,1.07,depth/2+.153],[.057,.52,.055],steel);
   const pier=side*(width*.40);
   tower.block([pier,1.18,depth/2+.039],[.58,2.02,.16],rim);
   tower.rod([side*1.41,2.18,depth/2-.01],[side*1.41,2.63,depth/2+.53],.039,.039,steel);
  }
  tower.block([0,2.22,depth/2+.49],[3.46,.19,1.35],rim);
  tower.block([0,.19,depth/2+.48],[2.9,.23,.92],concrete);

  for(let level=0;level<floors;level++){
   const y=lobby+(level+.53)*storey;
   tower.block([0,y-.98,0],[width-.12,.09,depth-.09],rim);
   for(const side of [-1,1]){
    for(let bay=0;bay<4;bay++){
     const wx=(bay-1.5)*(width-.7)/4;
     const wz=(bay-1.5)*(depth-.69)/4;
     const lamp=(level*5+bay*3+index*2+(side>0?1:0))%9===0;
     const pane=lamp?warmLight:glass.map(v=>v*(.83+((level+bay)%4)*.12));
     tower.block([wx,y,side*(depth/2-.134)],[(width-.7)/4-.085,1.57,.087],darkFrame);
     tower.block([wx,y,side*(depth/2-.081)],[(width-.7)/4-.205,1.34,.054],pane,"visor");
     tower.block([wx,y+.31,side*(depth/2-.045)],[(width-.7)/4-.22,.051,.021],steel);
     tower.block([side*(width/2-.152),y,wz],[.092,1.57,(depth-.69)/4-.085],darkFrame);
     tower.block([side*(width/2-.095),y,wz],[.054,1.34,(depth-.69)/4-.205],pane,"visor");
    }
   }
   if(index===0&&level%2===1){
    tower.block([.54,y-.82,depth/2+.51],[3.64,.20,1.14],rim);
    tower.rod([-1.23,y-.14,depth/2+1.01],[2.31,y-.14,depth/2+1.01],.037,.037,steel);
    for(const q of [-1.23,0,1.18,2.31]){
     tower.rod([q,y-.73,depth/2+1.01],[q,y-.14,depth/2+1.01],.031,.031,steel);
    }
   }
  }

  for(const side of [-1,1]){
   tower.block([side*(width/2-.20),roof+.39,0],[.22,.46,depth-.19],rim);
   tower.block([0,roof+.39,side*(depth/2-.20)],[width-.29,.46,.22],rim);
  }
  tower.block([-1.04,roof+.54,-.58],[1.78,.66,1.63],wall);
  for(let slat=0;slat<5;slat++){
   tower.block([-1.60+slat*.27,roof+.88,-.58],[.097,.10,1.45],steel);
  }
  if(index===1){
   tower.rod([1.45,roof+.23,-1.12],[1.45,roof+2.18,-1.12],.084,.045,steel);
   tower.rod([.79,roof+1.32,-1.12],[2.10,roof+1.32,-1.12],.033,.033,darkFrame);
   tower.rod([1.45,roof+2.13,-1.12],[1.45,roof+2.27,-1.12],.084,.072,gold,"beacon");
  }else{
   tower.rod([1.18,roof+.31,.34],[1.18,roof+.94,.34],.69,.69,steel,"armor",16);
   tower.rod([1.18,roof+.94,.34],[1.18,roof+1.11,.34],.69,.56,rim,"armor",16);
  }
 }
}

export function addLootChests(prop,ground){
 const boxes=[
  [-13.0,11.1,ground,.89,1.03],[-22.4,18.4,ground,.83,1.06],
  [-27.2,-8.1,ground,.28,1.20],[7.7,5.9,ground,.69,1.06],
  [12.3,15.6,()=>1.365,.80,.92],[19.4,-9.56,()=>6.055,.43,.88],
  [7.88,-6.53,ground,.59,1.12],[-4.88,-9.13,ground,.96,1.13]
 ];
 const bands=[.78,.38,.073],bronze=[.46,.214,.053],amber=[1,.63,.13],inset=[.043,.105,.162];
 for(const [index,[x,z,height,yaw,scale]] of boxes.entries()){
  const chest=prop(`Supply chest ${index+1}`,[x,height(x,z)-.026,z],yaw,scale);
  chest.block([0,.27,0],[1.47,.52,.88],inset);
  chest.block([0,.092,0],[1.53,.121,.947],bronze);
  for(const side of [-1,1]){
   const z2=side*.449;
   chest.block([0,.310,z2],[1.31,.26,.053],index%2?[.16,.21,.24]:[.249,.13,.041]);
   chest.block([0,.518,z2],[1.51,.069,.09],bands);
   for(const x2 of [-.62,.62]){
    chest.block([x2,.29,z2],[.089,.40,.081],gold,"brass");
    chest.block([x2,.173,z2+side*.049],[.033,.048,.025],amber);
   }
  }
  chest.shell([
   [0,.54,0,.738,.453],[0,.63,0,.733,.418],[0,.79,0,.679,.306],
   [0,.876,0,.531,.113],[0,.899,0,.07,.021]
  ],20,(row,sector)=>row===0||sector%5===0?gold:[.32,.157,.039],"armor");
  for(const x2 of [-.48,.48]){
   chest.block([x2,.738,.24],[.083,.22,.08],gold,"brass");
   chest.block([x2,.827,.13],[.085,.057,.293],gold,"brass");
  }
  chest.block([0,.469,.509],[.228,.219,.075],amber,"brass");
  chest.block([0,.487,.552],[.049,.083,.022],inset);
 }
}

export function addBananaRanger(prop,ground){
 const x=-10.2,z=12.6,scale=1.11;
 const hero=prop("Banana Ranger",[x,ground(x,z),z],.67,scale);
 const peel=[.99,.72,.080],bright=[1,.86,.156],edge=[.79,.50,.046],tip=[.23,.12,.045];
 const purple=[.28,.11,.46],teal=[.05,.43,.38],mint=[.68,.92,.58],ink=[.048,.065,.085];
 const skin=[
  [-.06,.73,0,.055,.047],[-.19,.85,0,.206,.174],[-.26,1.06,0,.305,.224],
  [-.28,1.34,0,.355,.27],[-.26,1.63,0,.379,.267],[-.18,1.89,.005,.337,.25],
  [-.057,2.14,.016,.282,.215],[.095,2.36,.02,.222,.170],[.283,2.54,.028,.157,.121],
  [.441,2.68,.036,.095,.081],[.501,2.82,.043,.062,.045],[.520,2.88,.044,.024,.024]
 ];
 hero.shell(skin,20,(row,sector)=>row===10?tip:sector%5===0?edge:sector%5===2?bright:peel,"armor");
 // Field vest straps, satchel and two-tone hiking boots.
 hero.rod([-.522,1.60,.16],[-.33,1.14,.271],.057,.064,purple,"canvas");
 hero.rod([.009,1.52,.20],[-.26,1.06,.271],.061,.059,purple,"canvas");
 hero.block([-.27,1.128,.282],[.21,.121,.044],mint);
 hero.block([-.598,1.06,.045],[.281,.287,.313],purple);
 hero.block([-.603,1.17,.211],[.247,.115,.036],teal);
 hero.block([-.595,1.12,.237],[.071,.108,.025],mint);
 hero.block([-.26,1.34,-.241],[.507,.476,.199],purple);
 hero.block([-.26,1.37,-.358],[.308,.217,.052],teal);

 for(const side of [-1,1]){
  const fx=-.248+side*.23,fz=side===-1?.105:-.072;
  const [footX,footY,footZ]=hero.world([fx,0,fz]);
  const stand=(ground(footX,footZ)-footY)/scale;
  hero.rod([-.25+side*.125,.91,0],[fx,.17+stand,fz],.09,.085,peel,"armor",9);
  hero.block([fx,.068+stand,fz+.053],[.228,.139,.350],ink);
  hero.shell([
   [fx,.080+stand,fz+.082,.117,.159],[fx,.171+stand,fz+.073,.117,.152],
   [fx,.240+stand,fz+.025,.100,.119],[fx,.271+stand,fz+.008,.081,.086]
  ],10,(row)=>row===0?mint:teal,"armor");
 }

 hero.rod([-.594,1.58,.046],[-.735,1.35,.082],.119,.091,purple,"canvas");
 hero.rod([-.735,1.35,.082],[-.611,1.157,.253],.085,.067,peel,"armor");
 hero.rod([-.636,1.22,.216],[-.594,1.127,.276],.088,.073,teal);
 hero.rod([.059,1.58,.031],[.316,1.53,.107],.120,.086,purple,"canvas");
 hero.rod([.316,1.53,.107],[.512,1.89,.20],.078,.064,peel,"armor");
 hero.rod([.484,1.848,.19],[.584,1.977,.211],.096,.078,teal);
 hero.block([.591,2.002,.216],[.201,.096,.133],ink);
 hero.block([.591,2.004,.295],[.151,.053,.031],mint,"visor");

 const face=[-.149,1.965,.232];
 for(const side of [-1,1]){
  const gx=face[0]+side*.104;
  hero.rod([gx,face[1],face[2]-.024],[gx,face[1],face[2]+.038],.088,.081,ink,"armor",14);
  hero.rod([gx,face[1],face[2]+.031],[gx,face[1],face[2]+.058],.067,.061,teal,"visor",14);
  hero.block([gx-.021,face[1]+.024,face[2]+.062],[.046,.027,.010],mint,"visor");
 }
 hero.block([face[0],face[1],face[2]+.036],[.079,.035,.035],ink);
 hero.rod([-.214,1.804,.255],[-.145,1.786,.271],.014,.014,tip,"armor",7);
 hero.rod([-.145,1.786,.271],[-.069,1.821,.253],.014,.015,tip,"armor",7);
}
