// Encode each relocated Wasm instruction stream separately, for random
// access by Ui. A literal run starts with n-1. A back reference stores
// (n-4)|128 followed by the 16-bit distance, in little endian order.
const at=new Int32Array(65536);
function pack(body) {
  const bytes=[];
  at.fill(-1);
  let start=0;
  function flush(i){
    while(start<i){
      const n=Math.min(i-start,128);
      bytes.push(n-1,...body.subarray(start,start+n));
      start+=n;
    }
  }
  function hash(i){
    return (Math.imul(body.readUInt32LE(i),0x9e3779b1)>>>16);
  }
  for(let i=0;i+4<=body.length;){
    const key=hash(i),p=at[key];
    at[key]=i;
    if(p<0 || i-p>65535 || body.readUInt32LE(p)!==body.readUInt32LE(i)){
      i++;continue;
    }
    let n=4;
    while(n<131 && i+n<body.length && body[p+n]===body[i+n])n++;
    flush(i);
    bytes.push(128+n-4,(i-p)&255,(i-p)>>8);
    start=i+n;
    while(++i+4<=body.length && i<start)at[hash(i)]=i;
    i=start;
  }
  flush(body.length);
  return Buffer.from(bytes);
}
module.exports=pack;
