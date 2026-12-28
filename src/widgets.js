// Feeds the Android home-screen widgets: a small map image of recent mesh
// traffic plus status and message text. Only runs while MeshMap is running.

const TILE = 'https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Base/MapServer/tile/';
const tileCache = new Map();

function lon2x(lon, z) { return (lon + 180) / 360 * 256 * 2 ** z; }
function lat2y(lat, z) { const r = lat * Math.PI / 180; return (1 - Math.log(Math.tan(r) + 1 / Math.cos(r)) / Math.PI) / 2 * 256 * 2 ** z; }

function loadTile(z, x, y) {
  const key = `${z}/${y}/${x}`;
  if (tileCache.has(key)) return tileCache.get(key);
  const p = new Promise(res => {
    const img = new Image();
    img.crossOrigin = 'anonymous';
    img.onload = () => res(img);
    img.onerror = () => res(null);
    img.src = TILE + key;
    setTimeout(() => res(null), 8000);
  });
  tileCache.set(key, p);
  if (tileCache.size > 80) tileCache.delete(tileCache.keys().next().value);
  return p;
}

// Draws the widget map. Falls back to no basemap if the tiles can't be used.
export async function renderMap({ center, zoom, nodes, recent, me, W = 540, H = 380 }) {
  const canvas = document.createElement('canvas');
  canvas.width = W; canvas.height = H;
  const g = canvas.getContext('2d');
  const cx = lon2x(center.lon, zoom), cy = lat2y(center.lat, zoom);
  const ox = cx - W / 2, oy = cy - H / 2;
  const P = (lat, lon) => [lon2x(lon, zoom) - ox, lat2y(lat, zoom) - oy];
  const draw = async withTiles => {
    g.fillStyle = '#3c3f46'; g.fillRect(0, 0, W, H);
    if (withTiles) {
      const tiles = [];
      for (let tx = Math.floor(ox / 256); tx <= Math.floor((ox + W) / 256); tx++)
        for (let ty = Math.floor(oy / 256); ty <= Math.floor((oy + H) / 256); ty++) tiles.push([tx, ty]);
      const imgs = await Promise.all(tiles.map(([tx, ty]) => loadTile(zoom, tx, ty)));
      imgs.forEach((img, i) => { if (img) g.drawImage(img, tiles[i][0] * 256 - ox, tiles[i][1] * 256 - oy); });
      g.fillStyle = 'rgba(10,10,12,0.25)'; g.fillRect(0, 0, W, H);
    }
    // nodes
    for (const n of nodes) {
      const [x, y] = P(n.lat, n.lon);
      if (x < -5 || y < -5 || x > W + 5 || y > H + 5) continue;
      g.fillStyle = n.repeater ? (n.recent ? '#f2f2f2' : 'rgba(214,214,218,0.55)') : 'rgba(110,111,117,0.8)';
      g.beginPath();
      if (n.repeater) { g.moveTo(x, y - 5); g.lineTo(x + 5, y); g.lineTo(x, y + 5); g.lineTo(x - 5, y); }
      else g.arc(x, y, 3, 0, Math.PI * 2);
      g.fill();
    }
    // streaks, newest brightest
    const now = Date.now();
    g.lineCap = 'round'; g.lineJoin = 'round';
    for (const r of recent) {
      const age = (now - r.t) / 1000; if (age > 180) continue;
      g.globalAlpha = Math.max(0.15, 1 - age / 180);
      g.strokeStyle = r.color; g.lineWidth = 3.5;
      g.beginPath();
      r.pts.forEach(([la, lo], i) => { const [x, y] = P(la, lo); i ? g.lineTo(x, y) : g.moveTo(x, y); });
      g.stroke();
      const [hx, hy] = P(...r.pts[r.pts.length - 1]);
      g.fillStyle = r.color; g.beginPath(); g.arc(hx, hy, 3.5, 0, Math.PI * 2); g.fill();
    }
    g.globalAlpha = 1;
    if (me) {
      const [x, y] = P(me.lat, me.lon);
      g.fillStyle = 'rgba(58,160,255,0.25)'; g.beginPath(); g.arc(x, y, 12, 0, Math.PI * 2); g.fill();
      g.fillStyle = '#3aa0ff'; g.strokeStyle = '#fff'; g.lineWidth = 3; g.beginPath(); g.arc(x, y, 6, 0, Math.PI * 2); g.fill(); g.stroke();
    }
  };
  try { await draw(true); return canvas.toDataURL('image/png'); }
  catch (e) { await draw(false); return canvas.toDataURL('image/png'); }
}
