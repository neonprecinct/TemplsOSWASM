// The browser clones its existing compiled module here. This calculation
// instance only uses a scratch array and never boots or mounts a second OS.
let kernel;
function unavailable() { throw new Error("Session service used in numeric partition"); }
self.onmessage = ({data: job}) => {
  if (job.module) {
    kernel = new WebAssembly.Instance(job.module, {
      math: Math, browser: {sin: Math.sin, cos: Math.cos, date: unavailable,
                            clock: unavailable, execute: unavailable, resume: unavailable}
    }).exports;
    return;
  }
  const {slot, serial, kind, lo, n, data} = job;
  if (data) new Uint8Array(kernel.memory.buffer, kernel.secondaryBuffer(), n*4).set(data);
  const result = kernel.secondaryCompute(kind, lo, n);
  if (data) data.set(new Uint8Array(kernel.memory.buffer, kernel.secondaryBuffer(), n*4));
  self.postMessage({slot, serial, result, data}, data ? [data.buffer] : []);
};
