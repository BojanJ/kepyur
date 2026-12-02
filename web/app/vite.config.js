// kepyur web: the page (Svelte). scripts/build-web.sh builds it into build/web/site, then puts the radio under
// r/<build>/: public/worker.js with kepyur.js + kepyur.wasm (emscripten's, loaded by URL, so never bundled).
import { defineConfig } from 'vite';
import { svelte } from '@sveltejs/vite-plugin-svelte';
import { execSync } from 'node:child_process';

// scripts/build-web.sh sets KEPYUR_BUILD: the page finds the radio under r/<build>/ with it
const build = process.env.KEPYUR_BUILD || (() => {
  try {
    return execSync('git rev-parse --short HEAD').toString().trim();
  } catch {
    return 'dev';
  }
})();

export default defineConfig({
  plugins: [svelte()],
  base: './', // GitHub Pages serves the site under /kepyur/
  define: { __BUILD__: JSON.stringify(build) },
  build: { outDir: '../../build/web/site', emptyOutDir: true, target: 'es2022' },
  test: { environment: 'node', include: ['src/**/*.test.js'] },
});
