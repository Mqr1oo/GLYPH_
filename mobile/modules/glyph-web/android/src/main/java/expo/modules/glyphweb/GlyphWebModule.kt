package expo.modules.glyphweb

import android.net.Uri
import expo.modules.kotlin.modules.Module
import expo.modules.kotlin.modules.ModuleDefinition

class GlyphWebModule : Module() {
  override fun definition() = ModuleDefinition {
    Name("GlyphWeb")

    // The server belongs to the process, not to this module: a reload of the
    // JS asks again and gets the same port, so the page keeps its origin.
    // packs: file:// URIs of the web app packs (App.tsx, from expo-asset);
    // empty serves the copy inside the APK.
    AsyncFunction("start") { packs: List<String> ->
      val context = requireNotNull(appContext.reactContext) { "The app is not ready yet" }
      GlyphWebServer.usePacks(packs.map { uri -> requireNotNull(Uri.parse(uri).path) { "Not a file: $uri" } })
      val port = GlyphWebServer.start(context.applicationContext.assets)
      mapOf("url" to "http://127.0.0.1:$port", "port" to port)
    }
  }
}
