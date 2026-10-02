// The web app bundled in the APK, served on 127.0.0.1 by
// android/.../GlyphWebServer.kt. See plugins/withGlyphWeb.js for how the
// files get there.

import { requireOptionalNativeModule } from 'expo';

export type WebServer = { url: string; port: number };

const native = requireOptionalNativeModule<{ start(): Promise<WebServer> }>('GlyphWeb');

/**
 * Starts the local server (once; later calls resolve with the same one).
 * `url` is the page origin, e.g. http://127.0.0.1:47631.
 */
export function start(): Promise<WebServer> {
  if (!native) return Promise.reject(new Error('This build of the app does not include the GLYPH web app.'));
  return native.start();
}
