// Compare le plugin à l'app : mêmes objets, mêmes frappes. Hauteurs mode à mode, puis énergie par octave sur 1 s.
const {execFileSync} = require('child_process'), fs = require('fs'), o = require('../mpc/objets.cjs'), E = o.moteur(), [,, bin, donnees] = process.argv;
const F = Object.keys(o.FORMES), M = Object.keys(E.MATERIALS), SR = 44100;
const bandes = x => { const n = 32768, re = new Float64Array(n), im = new Float64Array(n); for (let i = 0; i < Math.min(n, x.length); i++) re[i] = x[i]*(.5+.5*Math.cos(Math.PI*i/n));
  for (let i = 1, j = 0; i < n; i++) { let b = n>>1; for (; j&b; b >>= 1) j ^= b; j ^= b; if (i < j) [re[i], re[j]] = [re[j], re[i]]; }
  for (let l = 2; l <= n; l <<= 1) for (let i = 0; i < n; i += l) for (let k = 0; k < l/2; k++) { const a = -2*Math.PI*k/l, c = Math.cos(a), s = Math.sin(a), p = i+k, q = p+l/2, u = re[q]*c-im[q]*s, v = re[q]*s+im[q]*c; re[q] = re[p]-u; im[q] = im[p]-v; re[p] += u; im[p] += v; }
  const b = new Array(9).fill(1e-12); for (let i = 1; i < n/2; i++) { const f = i*SR/n, k = Math.floor(Math.log2(f/40)); if (k >= 0 && k < 9) b[k] += re[i]**2+im[i]**2; } const t = b.reduce((a, c) => a+c); return b.map(v => 10*Math.log10(v/t)); };
let pire = 0;
for (const [f, v, m, L, h, c, pt] of [['Disque','plaque','acier',.3,.004,.0004,.3],['Barre','plaque','palissandre',.3,.01,.0008,.1],['Goutte','bombe','verre',.2,.003,.0004,.5],['Cloche','tourne','bronze',.3,.012,.0005,.9],['Eclat','plein','granit',.5,0,.0004,.7],['Disque','gong','bronze',.9,.004,.002,.3],['Disque','peau','peau',.35,.0003,.001,.4],['Anneau','peau','mylar',.4,.0002,.0006,.5]]) {
  const mat = E.MATERIALS[m], al = o.masque(o.FORMES[f]), P = {size:L, thick:h, contact:c, sus:1, gesture:'frapper', mic:'air', skin:v === 'peau', tension:2500, depth:.2, glide:0, snare:0}; let mod;
  if (v === 'plaque' || v === 'peau') { const mesh = E.buildMesh(al, 256, 256, v === 'peau' ? 1300 : 1000); mod = {mesh, sol:v === 'peau' ? E.solveSkin(mesh, 100) : E.solveModes(mesh, mat, 130)}; }
  else mod = {vol:v === 'plein' ? E.buildVolume(al, 256, 256, mat, 'plein', .285, 0) : v === 'tourne' ? E.solveShell(E.turnedSurface(al, 256, 256, .02, 820), mat, h/L, 110) : E.solveShell(E.domeSurface(E.buildMesh(al, 256, 256, 820), v === 'gong' ? .07 : .3), mat, h/L, 110)};
  // point de frappe équivalent : même distance au centre
  if (mod.vol) { const s = mod.vol; P.h3 = v === 'tourne' ? [0, -.5+pt, .5] : [.5*pt, 0, .3]; } else { let cx = 0, cy = 0; const q = mod.sol; for (let i = 0; i < q.n; i++) { cx += q.m[i]*mod.mesh.X[i]/q.area; cy += q.m[i]*mod.mesh.Y[i]/q.area; } P.hx = cx+pt*.47*mod.mesh.size; P.hy = cy; }
  const r = E.synth(mod, mat, P, 1, 1.5), lignes = execFileSync(bin, [donnees, '/tmp/o.f32', F.indexOf(f), o.VOLUMES.indexOf(v), M.indexOf(m), L, h, c, pt, 1.5]).toString().trim().split('\n').map(l => l.split(' ').map(Number));
  const x = new Float32Array(new Uint8Array(fs.readFileSync('/tmp/o.f32')).buffer), top = r.bank.slice().sort((a, b) => b.amp-a.amp).slice(0, 15); let ec = [], es = [];
  for (const t of top) { const p = lignes.reduce((a, b) => Math.abs(b[0]/t.f-1) < Math.abs(a[0]/t.f-1) ? b : a); ec.push(Math.abs(1200*Math.log2(p[0]/t.f))); es.push(p[1]/t.sg); }
  ec.sort((a, b) => a-b); es.sort((a, b) => a-b); const A = bandes(r.s[0]), B = bandes(x), d = A.map((a, i) => Math.max(a, B[i]) > -25 ? Math.abs(a-B[i]) : 0);
  console.log([f, v, m].join(' ').padEnd(26), 'hauteurs : écart médian', ec[7].toFixed(1), 'cents, max', ec[14].toFixed(0), '| pertes x', es[7].toFixed(2), '| octaves app', A.map(v => v.toFixed(0)).join(' '), '| plugin', B.map(v => v.toFixed(0)).join(' ')); pire = Math.max(pire, ec[7]); }
if (pire > 40) { console.error('Hauteurs trop éloignées de l’app'); process.exit(1); }
