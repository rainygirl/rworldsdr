// ---- IMA ADPCM (port of OpenWebRX ImaAdpcmCodec) ----
const IDX = [-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8];
const STEP = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767];
class Adpcm {
  constructor() { this.reset(); }
  reset() { this.si = 0; this.pred = 0; this.step = 0; this.sync = 0; this.phase = 0; this.sb = new Uint8Array(4); this.sbi = 0; this.cnt = 0; }
  nib(n) {
    this.si = Math.min(Math.max(this.si + IDX[n], 0), 88);
    let d = this.step >> 3;
    if (n & 1) d += this.step >> 2;
    if (n & 2) d += this.step >> 1;
    if (n & 4) d += this.step;
    if (n & 8) d = -d;
    this.pred = Math.min(Math.max(this.pred + d, -32768), 32767);
    this.step = STEP[this.si];
    return this.pred;
  }
  decode(b) { const o = new Int16Array(b.length * 2); for (let i = 0; i < b.length; i++) { o[2*i] = this.nib(b[i] & 15); o[2*i+1] = this.nib(b[i] >> 4); } return o; }
  decodeSync(b) {
    const o = new Int16Array(b.length * 2); let k = 0;
    for (let i = 0; i < b.length; i++) {
      if (this.phase === 0) {
        if (b[i] !== 'SYNC'.charCodeAt(this.sync++)) this.sync = 0;
        if (this.sync === 4) { this.sbi = 0; this.phase = 1; }
      } else if (this.phase === 1) {
        this.sb[this.sbi++] = b[i];
        if (this.sbi === 4) { const v = new Int16Array(this.sb.buffer); this.si = v[0]; this.pred = v[1]; this.cnt = 1000; this.phase = 2; }
      } else {
        o[k++] = this.nib(b[i] & 15); o[k++] = this.nib(b[i] >> 4);
        if (this.cnt-- === 0) { this.sync = 0; this.phase = 0; }
      }
    }
    return o.subarray(0, k);
  }
}
