// The web app, served on 127.0.0.1 by android/.../GlyphWebServer.kt: from
// the packs App.tsx passes (scripts/pack-web.js; they arrive with builds
// and with EAS Updates), or from the copy in the APK
// (plugins/withGlyphWeb.js).

import { requireOptionalNativeModule } from 'expo';

export type WebServer = { url: string; port: number };

const native = requireOptionalNativeModule<{ start(packs: string[]): Promise<WebServer> }>('GlyphWeb');

/**
 * Starts the local server (once; later calls resolve with the same one and
 * switch it to these packs). `packs` are file:// URIs; empty serves the APK
 * copy. `url` is the page origin, e.g. http://127.0.0.1:47631.
 */
export function start(packs: string[] = []): Promise<WebServer> {
  if (!native) return Promise.reject(new Error('This build of the app does not include the GLYPH web app.'));
  return native.start(packs);
}
