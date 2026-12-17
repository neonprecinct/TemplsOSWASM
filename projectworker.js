// Run the mounted project with fresh Wasm state for every page load.
import {projectCycle} from "./projectcycle.js";

async function read(name) {
  const r=await fetch(name,{cache:"no-store"});
  if (!r.ok) throw Error(name+" HTTP "+r.status);
  return new Uint8Array(await r.arrayBuffer());
}
projectCycle(read,(...parts)=>postMessage({log:parts.join(" ")}),
             data=>crypto.subtle.digest("SHA-256",data))
  .then(report=>{
    if (!report?.complete) throw Error("The project check did not finish.");
    postMessage({report});
  })
  .catch(error=>postMessage({error:String(error),stack:error.stack}));
