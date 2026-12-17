import {compilerCycle} from "./compilercycle.js";
async function read(name){
  const response=await fetch(name);
  if(!response.ok)throw Error(name+" HTTP "+response.status);
  return new Uint8Array(await response.arrayBuffer());
}
compilerCycle(read,(...items)=>postMessage({log:items.join(" ")}),
  bytes=>crypto.subtle.digest("SHA-256",bytes))
  .then(report=>postMessage({report}),err=>postMessage({error:String(err)}));
