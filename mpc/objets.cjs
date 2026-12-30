// Calcule les objets du plugin MPC avec le moteur de l'app (engine.js) : une MPC est trop lente pour résoudre les vibrations.
// Usage : node objets.cjs <sortie objets.bin>   (long : quelques minutes sur plusieurs cœurs ; le résultat est gardé dans le dépôt)
//
// Pour chaque forme x volume x famille de matière (x finesse pour les coques) : 96 modes, chacun avec sa valeur propre,
// sa réponse à 16 points de frappe du milieu vers le bord, ce que deux oreilles en reçoivent selon la fréquence, et le micro de contact.
// Matière exacte, taille, épaisseur et tension sont appliquées ensuite par le plugin : ce sont des lois simples.
const fs = require('fs'), vm = require('vm'), os = require('os'), path = require('path'), {Worker, isMainThread, workerData, parentPort} = require('worker_threads');
const NM = 96, PTS = 16, KL = 12, OCT = 56, W = 256;
const VOLUMES = ['plaque', 'gong', 'bombe', 'tourne', 'plein', 'peau'], FINESSES = [.003, .012, .045];
const FAMILLES = ['verre', 'bronze', 'palissandre', 'epicea'];

/* ---------- formes : celles de l'app, plus deux silhouettes à tourner ---------- */
const C = 128, poly = (n, f) => Array.from({length:n}, (_, i) => { const a = i/n*2*Math.PI, r = [].concat(f(a, i)), q = r[1] ?? r[0]; return [C+r[0]*Math.cos(a), C+q*Math.sin(a)]; });
const fill = p => ({t:'fill', p}), rod = (p, w = 13) => ({t:'rod', p, w}), cut = p => ({t:'cut', p});
const profil = l => [...l.map(([r, y]) => [C+r, y]), ...l.slice().reverse().map(([r, y]) => [C-r, y])];
const FORMES = {
  Disque:[fill(poly(80, () => 100))], Barre:[fill([[18,104],[238,104],[238,152],[18,152]])], Goutte:[fill(poly(90, a => [92+16*Math.cos(a), 78*Math.sin(Math.abs(a-Math.PI)/2)+6]))],
  Etoile:[fill(poly(10, (a, i) => i%2 ? 48 : 108))], Anneau:[fill(poly(80, () => 104)), cut(poly(60, () => 58))],
  Diapason:[rod([[92,20],[92,130],[98,150],[112,162],[128,166],[144,162],[158,150],[164,130],[164,20]],15), rod([[128,166],[128,236]],15)],
  Spirale:[rod(Array.from({length:150}, (_, i) => { const a = i/149*5.6*Math.PI, r = 14+i*.62; return [C+r*Math.cos(a), C+r*Math.sin(a)]; }), 9)],
  Eclat:[fill([[40,70],[118,26],[176,52],[232,128],[186,150],[204,214],[120,196],[72,228],[60,150],[24,124]])],
  Cloche:[fill(profil([[8,30],[34,34],[50,48],[56,75],[60,110],[66,145],[78,180],[98,215],[104,226]]))],
  Bol:[fill(profil([[96,60],[95,90],[88,125],[72,160],[46,188],[14,200]].reverse()))]};
const dansPoly = (p, x, y) => { let c = false; for (let i = 0, j = p.length-1; i < p.length; j = i++) { const a = p[i], b = p[j]; if ((a[1] > y) !== (b[1] > y) && x < (b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0]) c = !c; } return c; };
const pres = (p, x, y) => { let m = 1e9; for (let i = 1; i < p.length; i++) { const [a, b] = [p[i-1], p[i]], dx = b[0]-a[0], dy = b[1]-a[1], t = Math.max(0, Math.min(1, ((x-a[0])*dx+(y-a[1])*dy)/(dx*dx+dy*dy))); m = Math.min(m, Math.hypot(x-a[0]-t*dx, y-a[1]-t*dy)); } return m; };
function masque(ops) { // 4 x 4 échantillons par pixel, comme l'adoucissement du navigateur
  const o = new Uint8Array(W*W), S = 4; for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) { let n = 0; for (let j = 0; j < S; j++) for (let i = 0; i < S; i++) { const u = x+(i+.5)/S, v = y+(j+.5)/S; let d = false; for (const q of ops) { const h = q.t === 'rod' ? pres(q.p, u, v) <= q.w/2 : dansPoly(q.p, u, v); if (h) d = q.t !== 'cut'; } n += d; } o[y*W+x] = Math.round(255*n/S/S); } return o; }

const moteur = () => { const c = {console, Math, TextEncoder, Date}; c.globalThis = c; vm.createContext(c);
  vm.runInContext(fs.readFileSync(path.join(__dirname, '../app/src/main/assets/engine.js'), 'utf8')+';globalThis.E={MATERIALS,buildMesh,solveModes,solveSkin,solveShell,domeSurface,turnedSurface,buildVolume,modeBank,synth};', c); return c.E; };
const klDe = i => .1*4000**(i/(KL-1));

function calculer(E, forme, vol, fam, fin) {
  const al = masque(FORMES[forme]), mat = E.MATERIALS[fam]; let n, X, aire, un, tot, lam, vols = null, oreille, bords;
  if (vol === 'plaque' || vol === 'peau') { const mesh = E.buildMesh(al, W, W, vol === 'peau' ? 1300 : 1000), s = vol === 'peau' ? E.solveSkin(mesh, NM) : E.solveModes(mesh, mat, NM+20), S = 1/mesh.size; n = s.n; lam = s.lam; aire = s.m; vols = s.vol;
    let cx = 0, cy = 0; for (let i = 0; i < n; i++) { cx += s.m[i]*mesh.X[i]/s.area; cy += s.m[i]*mesh.Y[i]/s.area; }
    X = Array.from({length:n}, (_, i) => [(mesh.X[i]-cx)*S, (mesh.Y[i]-cy)*S, 0]); un = (k, i) => s.phi[k*n+i]; tot = null;
    oreille = vol === 'peau' ? dx => X.map(p => Math.sqrt((p[0]-dx-.2)**2+(p[1]+.4)**2+.35)) : dx => X.map(p => Math.sqrt((p[0]-dx)**2+(p[1]-.12)**2+.3)); }
  else { const s = vol === 'plein' ? E.buildVolume(al, W, W, mat, 'plein', .285, 0) : vol === 'tourne' ? E.solveShell(E.turnedSurface(al, W, W, forme === 'Cloche' ? .02 : forme === 'Bol' ? 0 : .4, 820), mat, fin, NM+14)
      : E.solveShell(E.domeSurface(E.buildMesh(al, W, W, 820), vol === 'gong' ? .07 : .3), mat, fin, NM+14);
    n = s.n; lam = s.lam; aire = s.aw; X = Array.from({length:n}, (_, i) => [s.P[3*i], s.P[3*i+1], s.P[3*i+2]]);
    un = (k, i) => { const q = 3*(k*n+i); return s.phi[q]*s.N[3*i]+s.phi[q+1]*s.N[3*i+1]+s.phi[q+2]*s.N[3*i+2]; }; tot = (k, i) => { const q = 3*(k*n+i); return s.phi[q]**2+s.phi[q+1]**2+s.phi[q+2]**2; };
    oreille = dx => X.map(p => Math.hypot(p[0]-dx-.28, p[1]+.5, p[2]-.62)); }
  // points de frappe : du milieu (ou du sommet d'un objet tourné) vers le bout, en restant du même côté
  const haut = i => vol === 'tourne' ? X[i][2] > -.02 : vol === 'plaque' || vol === 'peau' || X[i][2] >= 0 || vol !== 'plein', ray = i => vol === 'tourne' ? X[i][1] : Math.hypot(X[i][0], X[i][1]);
  const inv = vol === 'tourne' && forme === 'Bol'; let r0 = 1e9, r1 = -1e9, bout = 0; const cand = []; for (let i = 0; i < n; i++) if (aire[i] > 0 && haut(i)) { cand.push(i); const r = ray(i); r0 = Math.min(r0, r); if (r > r1) { r1 = r; bout = i; } }
  const dir = Math.atan2(X[bout][1], X[bout][0])+(vol === 'plaque' || vol === 'peau' ? .13 : 0), pts = []; for (let j = 0; j < PTS; j++) { const t = (j+.35)/(PTS-.3)*(vol === 'peau' ? .93 : 1), u = inv ? 1-t : t, rc = r0+(r1-r0)*u, sc = [];
    for (const i of cand) { let e; if (vol === 'tourne') e = Math.hypot(X[i][1]-rc, .5*Math.hypot(X[i][0]-.2*Math.max(0, X[i][2]), 0), X[i][2] < 0 ? 1 : 0); else { let d = Math.atan2(X[i][1], X[i][0])-dir; d = Math.atan2(Math.sin(d), Math.cos(d)); e = Math.hypot(ray(i)-rc, .4*d*Math.max(.05, ray(i)), vol === 'plein' ? .3*(X[i][2]-.14) : 0); } sc.push([e, i]); }
    sc.sort((a, b) => a[0]-b[0]); const h = sc.slice(0, 3); let s = 0; for (const a of h) { a[0] = 1/(a[0]+.004); s += a[0]; } pts.push(h.map(([w, i]) => [w/s, i])); }
  let a0 = 0, b0 = 0; for (let i = 0; i < n; i++) { const u = X[i][0]+.31*X[i][1]; if (u < X[a0][0]+.31*X[a0][1]) a0 = i; if (u > X[b0][0]+.31*X[b0][1]) b0 = i; }
  if (vol === 'peau') { const pr = (x, y) => { let b = 0, m = 1e9; for (let i = 0; i < n; i++) { const d = Math.hypot(X[i][0]-x, X[i][1]-y); if (d < m) { m = d; b = i; } } return b; }; a0 = pr(-.2, .12); b0 = pr(.2, .12); }
  const ears = [oreille(-.35), oreille(.35)], rm = ears.map(r => { let a = 0, b = 0; for (let i = 0; i < n; i++) { a += r[i]*aire[i]; b += aire[i]; } return a/b; });
  const buf = Buffer.alloc(8+NM*OCT), nm = Math.min(NM, lam.length); buf.writeUInt32LE(nm, 0); let at = 0; for (let i = 0; i < n; i++) at += aire[i]; buf.writeFloatLE(at, 4);
  const v = new Float64Array(n);
  for (let k = 0; k < nm; k++) { const o = 8+k*OCT; let sn = 0, st = 0; for (let i = 0; i < n; i++) { v[i] = un(k, i); sn += v[i]**2*aire[i]; st += (tot ? tot(k, i) : v[i]**2)*aire[i]; }
    const p = pts.map(h => h.reduce((s, [w, i]) => s+w*v[i], 0)), pc = [v[a0], v[b0]], mp = Math.max(...p.map(Math.abs), ...pc.map(Math.abs), 1e-9);
    const g = []; for (let e = 0; e < 2; e++) for (let q = 0; q < KL; q++) { const kl = klDe(q); let re = 0, im = 0; for (let i = 0; i < n; i++) { const a = aire[i]*v[i]/ears[e][i], t = kl*(ears[e][i]-rm[e]); re += a*Math.cos(t); im += a*Math.sin(t); } g.push((re < 0 ? -1 : 1)*Math.hypot(re, im)); }
    const mg = Math.max(...g.map(Math.abs), 1e-12), b8 = x => Math.max(-127, Math.min(127, Math.round(127*Math.sign(x)*Math.sqrt(Math.abs(x)))));
    buf.writeFloatLE(Math.max(0, lam[k]), o); buf.writeFloatLE(mp, o+4); buf.writeFloatLE(mg, o+8); buf.writeFloatLE(vols ? vols[k] : sn/st, o+12); // vols : variation de volume d'une peau
    p.forEach((x, j) => buf.writeInt8(Math.round(127*x/mp), o+16+j)); g.forEach((x, j) => buf.writeInt8(b8(x/mg), o+32+j)); }
  // le micro de contact, à part
  const ct = Buffer.alloc(NM*2); for (let k = 0; k < nm; k++) { const mp = buf.readFloatLE(8+k*OCT+4); ct.writeInt8(Math.round(127*un(k, a0)/mp), 2*k); ct.writeInt8(Math.round(127*un(k, b0)/mp), 2*k+1); }
  return Buffer.concat([buf, ct]);
}
const TACHES = []; for (const f of Object.keys(FORMES)) for (const v of VOLUMES) for (const m of v === 'peau' ? ['peau'] : FAMILLES) for (const t of ['gong', 'bombe', 'tourne'].includes(v) ? FINESSES : [0]) TACHES.push([f, v, m, t]);

module.exports = {FORMES, VOLUMES, FAMILLES, FINESSES, TACHES, masque, moteur, calculer, NM, PTS, KL};
if (require.main === module || !isMainThread) {
  if (isMainThread) { const res = new Array(TACHES.length); let i = 0, fait = 0; const t0 = Date.now();
    const lancer = () => { const w = new Worker(__filename, {workerData:1}); w.on('message', m => { if (m) { res[m.i] = Buffer.from(m.b); if (++fait%50 === 0) console.log(fait+'/'+TACHES.length, Math.round((Date.now()-t0)/1e3)+' s'); } if (i < TACHES.length) w.postMessage(i++); else { w.terminate(); if (fait === TACHES.length && !lancer.fini) { lancer.fini = 1; fs.writeFileSync(process.argv[2], Buffer.concat(res)); console.log('OK', TACHES.length, 'objets,', Buffer.concat(res).length, 'octets'); } } }); w.on('error', e => { console.error(e); process.exit(1); }); };
    for (let k = 0; k < os.cpus().length; k++) lancer(); }
  else { const E = moteur(); parentPort.on('message', i => parentPort.postMessage({i, b:calculer(E, ...TACHES[i])})); parentPort.postMessage(null); }
}
