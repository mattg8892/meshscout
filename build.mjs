import * as esbuild from 'esbuild';
import { mkdirSync, copyFileSync, cpSync, readFileSync, writeFileSync } from 'node:fs';

mkdirSync('www', { recursive: true });
const pkg = JSON.parse(readFileSync('package.json', 'utf8'));
await esbuild.build({
  entryPoints: ['src/main.js'],
  bundle: true,
  format: 'esm',
  target: 'es2020',
  minify: true,
  sourcemap: false,
  outfile: 'www/app.js',
  external: ['@noble/curves/ed25519'],
  define: { __VERSION__: JSON.stringify(pkg.version), __BUILD__: JSON.stringify(Number(process.env.MESHSCOUT_BUILD || process.env.GITHUB_RUN_NUMBER || 0)) },
});
copyFileSync('src/index.html', 'www/index.html');
copyFileSync('src/styles.css', 'www/styles.css');
cpSync('src/fonts', 'www/fonts', { recursive: true });
copyFileSync('node_modules/leaflet/dist/leaflet.css', 'www/leaflet.css');
cpSync('node_modules/leaflet/dist/images', 'www/images', { recursive: true });
console.log('built www/');
