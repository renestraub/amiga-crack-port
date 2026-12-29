// The web version's sound (v2, code review 2026-12-26 L16): an AudioWorklet, so the sound runs in the audio thread and
// a busy page does not interrupt it. It has an instance of its own of crack.wasm (port/web/app/crack.c) with only the
// mixer: the page (app.js) hands over the module's bytes and the effect WAVs and the music file at the start, then
// posts the sound and music requests its own instance collects (wa_reqs); here wa_apply passes them to the mixer and
// process() renders 128 stereo samples at a time (wa_render), as the ScriptProcessor did on the page before.
'use strict';

class CrackAudio extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const {wasm, files, reqSize} = options.processorOptions;
    this.w = null;
    this.waiting = [];   // requests posted before the module is ready
    this.size = reqSize;
    this.port.onmessage = e => (this.w ? this.apply(e.data) : this.waiting.push(e.data));
    WebAssembly.instantiate(wasm, {}).then(({instance}) => {
      const w = instance.exports;
      for (const [id, buf] of files) {
        const p = w.wa_alloc(buf.byteLength);
        if (!p) throw new Error('out of memory');
        new Uint8Array(w.memory.buffer).set(new Uint8Array(buf), p);
        w.wa_file(id, p, buf.byteLength);
      }
      if (!w.wa_audio_init(sampleRate)) throw new Error('the sound data is not readable');
      this.cap = 256;   // requests per wa_apply
      this.buf = w.wa_alloc(this.cap * this.size);
      if (!this.buf) throw new Error('out of memory');
      this.w = w;
      this.waiting.forEach(b => this.apply(b));
      this.waiting = [];
      this.port.postMessage('ready');
    }).catch(e => this.port.postMessage('error: ' + e.message));
  }

  apply(b) {   // an ArrayBuffer of n requests (WaReq, wa_req_size bytes each)
    const w = this.w, n = b.byteLength / this.size;
    for (let i = 0; i < n; i += this.cap) {
      const k = Math.min(this.cap, n - i);
      new Uint8Array(w.memory.buffer).set(new Uint8Array(b, i * this.size, k * this.size), this.buf);
      w.wa_apply(this.buf, k);
    }
  }

  process(inputs, outputs) {
    const out = outputs[0], w = this.w;
    if (!w || out.length < 2) return true;   // silence until the module is ready
    const n = out[0].length;
    w.wa_render(n);
    const l = new Float32Array(w.memory.buffer, w.wa_out_l(), n), r = new Float32Array(w.memory.buffer, w.wa_out_r(), n);
    for (let i = 0; i < n; i++) {
      out[0][i] = Math.max(-1, Math.min(1, l[i]));
      out[1][i] = Math.max(-1, Math.min(1, r[i]));
    }
    return true;
  }
}

registerProcessor('crack-audio', CrackAudio);
