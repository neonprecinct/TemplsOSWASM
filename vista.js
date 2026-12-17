// Original low-resolution artwork. Render only at layout changes, never during guest execution.
function paint(canvas,w,h) {
  canvas.width=w;canvas.height=h;
  const c=canvas.getContext("2d");
  const rect=(x,y,a,b,color)=>{
    c.fillStyle=color;
    c.fillRect(Math.round(x),Math.round(y),Math.round(a),Math.round(b));
  };
  const dot=(x,y,color)=>rect(x,y,1,1,color);
  function oval(x,y,rx,ry,color){
    for(let j=-ry;j<=ry;j++){
      const n=Math.round(rx*Math.sqrt(1-j*j/(ry*ry)));
      rect(x-n,y+j,n*2+1,1,color);
    }
  }
  function star(x,y,n,color){
    rect(x-n,y,2*n+1,1,color);rect(x,y-n-1,1,2*n+3,color);
    if(n>=3)rect(x-1,y-1,3,3,color);
    dot(x,y,"#fffdeb");
  }
  return {rect,dot,oval,star,c};
}
function title(){
  const letters=[
    ["11111111111","11111111111","11001110011","10001110001","00001110000","00001110000","00001110000","00001110000","00001110000","00001110000","00001110000","00111111100"],
    ["001111100","011001110","111000111","111111111","111111111","111000000","111000001","011100111","001111110"],
    ["11101100110","11111111111","01110111011","01110111011","01110111011","01110111011","01110111011","01110111011","111101110111"],
    ["111011100","111111110","011100111","011100111","011100111","011100111","011100111","011111110","011111100","011100000","011100000","111110000"],
    ["111100","111100","011100","011100","011100","011100","011100","011100","011100","011100","011100","111110"],
    [],
    ["00011111000","00111111100","01110001110","11100000111","11100000111","11100000111","11100000111","11100000111","11100000111","01110001110","00111111100","00011111000"],
    ["001111101","011111111","111000111","111000001","111100000","011111100","000111110","000001111","100000111","111000111","111111110","101111100"]
  ];
  letters[5]=letters[1];
  const a=document.querySelector("#wordmark"), {rect,star,c}=paint(a,86*2,69);
  const dots=[];let start=4;
  letters.forEach((letter,i)=>{
    const y=[0,4,6,7].includes(i)?34:40;
    letter.forEach((row,r)=>Array.from(row).forEach((v,j)=>{
      if(v==='1') dots.push([start+j*2,y+r*2]);
    }));
    start+=Math.max(...letter.map(l=>l.length))*2+2;
  });
  for(const [x,y] of dots)rect(x-2,y-2,6,9,"#140e35");
  for(const [x,y] of dots)rect(x,y+3,2,2,"#955348");
  for(const [x,y] of dots)rect(x,y,2,2,y<44?"#fffbea":y<52?"#fff3ca":"#ffda8e");
  // A winged gold cross.
  c.translate(2,0);
  for(const sign of [-1,1]){
    for(let k=0;k<4;k++){
      const len=27-5*k;
      for(let i=0;i<len;i++){
        const x=84+sign*(6+i)-(sign===1?0:1),y=13+3*k-Math.floor(i*i/85);
        rect(x,y,1,4,"#311845");rect(x,y,1,2,k<2?"#ffe9a8":"#ffc36b");
      }
    }
    star(84+43*sign,11,1,"#ffdc8e");
  }
  rect(81,1,6,29,"#311845");rect(75,8,18,6,"#311845");
  rect(82,1,4,27,"#f6a545");rect(75,9,18,4,"#f6a545");
  rect(82,1,3,26,"#ffdf78");rect(75,9,17,3,"#ffdf78");
  rect(82,1,1,25,"#fff9c7");rect(75,9,17,1,"#fff9c7");
}
function scene(){
  const h=300,w=Math.max(116,Math.round(innerWidth/innerHeight*h));
  const canvas=document.querySelector("#sky"),{rect,dot,oval,star,c}=paint(canvas,w,h);
  let seed=74509;
  const rnd=n=>{seed=(Math.imul(seed,1664525)+1013904223)>>>0;return Math.floor(n*seed/4294967296);};
  function ramp(stops){
    for(let k=1;k<stops.length;k++){
      const [a,s]=stops[k-1],[b,t]=stops[k];
      for(let y=a;y<b;y++){
        const colors=[0,2,4].map(i=>Math.round(parseInt(s.slice(i,i+2),16)*(b-y)/(b-a)+parseInt(t.slice(i,i+2),16)*(y-a)/(b-a)));
        rect(0,y,w,1,"rgb("+colors.join(",")+")");
      }
    }
  }
  ramp([[0,"0c0c32"],[52,"242464"],[97,"47429e"],[133,"8460c9"],[165,"d67cc2"],[196,"ffa88a"],[216,"ffdf96"],[240,"ce77a7"],[300,"181438"]]);
  for(let i=0;i<w*.96;i++){
    const x=rnd(w),y=rnd(165);
    if(y+rnd(68)>166||Math.abs(x-w/2)<Math.min(90,w*.38)&&y>24&&y<114)continue;
    if(i%19===0)star(x,y,1+rnd(2),["#ffe7ab","#a5d3ff","#f9dafa"][rnd(3)]);
    else dot(x,y,["#acabee","#ffdebe","#8881c8","#5b51a0","#e1dbff"][rnd(5)]);
  }
  const moon=Math.round(.735*w);
  // Thin crescent with a soft stepped halo.
  if(w>345){
    for(let i=5;i;i--)oval(moon,52,11+4*i,11+4*i,"#f6cdff09");
    for(let y=-12;y<=12;y++)for(let x=-12;x<=12;x++){
      if(x*x+y*y<=144&&(x-6)**2+(y+5)**2>142)
        dot(moon+x,52+y,y<8?"#fff5c8":"#ffdc9e");
    }
  }
  for(const [x,y,len] of [[.28,46,18],[.21,81,8],[.86,92,12],[.64,23,9]]){
    for(let i=0;i<len;i++)rect(w*x+i,y-(i>>1),1,1,i<3?"#ffecc4":i<len/2?"#dfbffa99":"#dfbffa4a");
  }
  // Clouds made of stepped banks, with colored undersides and gold edges.
  function cloud(x,y,r,tones) {
    const lumps=[];
    for(let i=-r;i<=r;i+=3+rnd(4)){
      let s=Math.round((.10+rnd(18)*.01)*r*(1-Math.abs(i/r)**2));
      if(s>1)lumps.push([x+i,y-rnd(s>>1),s+rnd(6),s]);
    }
    for(let k=0;k<tones.length;k++){
      for(const [a,b,rx,ry] of lumps){
        const ht=Math.max(1,ry-Math.floor(k*ry/4));
        oval(a,b+[0,1,4,7][k],rx,ht,tones[k]);
      }
      rect(x-r,y+k*2,r*2,1,tones[k]);
    }
    for(let i=0;i<10;i++)rect(x-r+rnd(r*1.7),y+rnd(11),2+rnd(17),1,tones[rnd(4)]);
  }
  const far=["#b87ad4","#9761c4","#8153b2","#61489f"];
  const near=["#ffce94","#ff9a9f","#df76ac","#a253a6"];
  const mid=["#ffdc9e","#ffa482","#ee879d","#e078a8"];
  for(const [x,y,r] of [[.05,104,78],[.3,131,61],[.87,116,83],[.99,97,50]])cloud(x*w,y,r,far);
  for(const [x,y,r] of [[.02,156,83],[.18,175,92],[.79,169,72],[.97,145,95],[.55,182,76]])cloud(x*w,y,r,near);
  for(let x=-15;x<w+40;x+=50)cloud(x,200-rnd(10),34+rnd(19),mid);
  for(let i=0;i<60;i++)rect(rnd(w),191+rnd(23),3+rnd(30),1,"#ffd194");
  // Distant shoreline and reflection.
  function ridge(offset,base,range,shade,accent) {
    let drift=0;
    for(let x=0;x<w;x++){
      drift=Math.min(4,Math.max(-4,drift+rnd(3)-1));
      const dy=Math.sin(x*.036+offset)+.55*Math.cos(x*.09-offset)+.18*Math.cos(.24*x);
      const y=Math.floor(base+range*dy+drift);
      rect(x,y,1,229-y,shade);
      if(Math.cos(x*.036+offset)>0)rect(x,y,1,1+rnd(4),accent);
    }
  }
  ridge(2,196,9,"#a05493","#e087a4");
  ridge(-2,208,8,"#633e87","#904d97");
  ridge(0,219,5,"#342d6b","#533984");
  ramp([[226,"e496ae"],[236,"9659a1"],[260,"453077"],[300,"191639"]]);
  for(let i=0;i<w*2;i++)rect(rnd(w),226+rnd(65),1+rnd(8),1,["#ffc59085","#ff9e8e60","#542f7d66","#38307088"][rnd(4)]);
  // Receding colonnades on the headlands.
  function flank(reverse){
    c.save();
    if(reverse){c.translate(w,0);c.scale(-1,1);}
    const edge=Math.max(0,Math.floor(w*.094));
    function column(x,top,foot,b,light){
      const pal=light?["#181439","#2b2255","#443074","#64418a","#98579a","#ed8e9b","#ffc18c"]:
                    ["#2b1d51","#432963","#643579","#81428a","#a95292","#cd668c","#f88e85"];
      const width=b*2;
      function slab(y,a,offset,p){
        rect(x-b-offset,y,width+2*offset,a,pal[p]);
        rect(x-b-offset,y,3,a,pal[0]);
        rect(x+b+offset-3,y,3,a,pal[5]);rect(x+b+offset-1,y,1,a,pal[6]);
      }
      slab(top+9,foot-top-8,0,1);
      const stride=Math.max(2,Math.floor(width/7));
      for(let j=-b;j<b-1;j+=stride){
        const shade=1+Math.floor(3.1*(j+b)/width);
        const dx=x+j,len=foot-top-17;
        rect(dx,top+12,stride,len,pal[shade]);
        rect(dx,top+15,1,len-4,pal[shade-1]);
        rect(dx+stride-1,top+15,1,len-3,pal[shade+1]);
        for(let i=0;i<len/7;i++)rect(dx+rnd(stride),top+17+rnd(len-6),1,1+rnd(4),pal[shade-1]+"77");
      }
      rect(x+b-1,top+11,1,foot-top-11,pal[6]);
      for(const y of [top+Math.floor((foot-top)*.35),top+Math.floor((foot-top)*.73)])slab(y,1,0,0);
      slab(foot-7,2,1,3);slab(foot-5,2,3,1);slab(foot-3,3,5,2);slab(foot,4,7,0);
      slab(top,3,7,3);slab(top+3,2,6,0);slab(top+5,4,4,2);slab(top+9,2,2,3);slab(top+11,1,1,0);
      for(let j=-b-3;j<b+4;j+=3)rect(x+j,top+5,1,3,pal[0]);
      for(const dx of [-b-3,b+3]){
        oval(x+dx,top+7,4,4,pal[1]);oval(x+dx+1,top+6,3,3,pal[4]);
        oval(x+dx,top+7,2,2,pal[0]);dot(x+dx,top+7,pal[5]);
      }
      if(light) {
        for(let k=0;k<6;k++){
          let j=x-b-4+rnd(b*2);
          for(let n=0;n<9+rnd(22);n++){
            j+=rnd(3)-1;
            rect(j,top+n,1+rnd(3),1+rnd(3),["#181b44","#363070","#544080"][rnd(3)]);
          }
        }
      }
    }
    if(w>=340){
      for(let i=0;i<3;i++){
        let x=edge+Math.round((i+1)*w*.049),y=119+i*26+(reverse?12:0);
        column(x,y,235-i*3,Math.max(4,9-2*i),false);
      }
      column(edge+3,29,252,15,true);
      for(let j=0;j<6;j++){
        const len=edge+34+j*6;
        rect(0,253+j*5,len,5,"#221948");
        rect(0,253+j*5,len,1,"#79468a");
        rect(len-7,253+j*5,7,1,"#f19996");
      }
    }
    // Cypress and laurel silhouettes framing the foreground.
    function cypress(x,end,height,r) {
      for(let t=0;t<height;t++){
        const width=Math.floor(r*Math.sin(Math.PI*.84*t/height)**.8);
        rect(x-width-rnd(3),end-height+t,2*width+rnd(4)+1,2,"#17153e");
        if(rnd(3)===1)dot(x+width,end-height+t,"#553676");
      }
    }
    cypress(2,261,146,15);cypress(17,262,89,8);
    cypress(edge+25,256,61,6);cypress(edge+37,255,46,5);
    let level=0;
    for(let x=0;x<w*.46;x++){
      level=Math.min(5,Math.max(-6,level+rnd(5)-2));
      const y=231+Math.floor(77*Math.sqrt(x/(w*.46)))+level;
      rect(x,y,1,312-y,"#100f30");
      for(let j=0;j<4;j++){
        const oy=y-rnd(13),size=1+rnd(4);
        rect(x,oy,2,17,"#171338");rect(x,oy,size+1,2,"#352059");
        rect(x+size,oy-1,1,2,"#744084");
        if(rnd(8)===1)rect(x,oy,2,2,rnd(2)?"#f38f95":"#bf5990");
      }
    }
    for(let j=0;j<32;j++){
      const x=rnd(edge+67),y=200+rnd(87);
      if(x>w/2-48 && y>235)continue;
      if(rnd(3)===0)star(x,y,1,"#ffb875");else dot(x,y,"#ffdda1");
    }
    c.restore();
  }
  flank(false);flank(true);
}
export function decorate(){
  title();scene();
  let prev=innerWidth+":"+innerHeight;
  addEventListener("resize",()=>{
    const key=innerWidth+":"+innerHeight;
    if(!document.querySelector("#landing").hidden&&prev!==key){scene();prev=key;}
  });
}
export {scene};
