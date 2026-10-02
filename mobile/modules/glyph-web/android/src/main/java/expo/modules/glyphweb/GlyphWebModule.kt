package expo.modules.glyphweb

import expo.modules.kotlin.modules.Module
import expo.modules.kotlin.modules.ModuleDefinition

class GlyphWebModule : Module() {
  override fun definition() = ModuleDefinition {
    Name("GlyphWeb")

    // The server belongs to the process, not to this module: a reload of the
    // JS asks again and gets the same port, so the page keeps its origin.
    AsyncFunction("start") {
      val context = requireNotNull(appContext.reactContext) { "The app is not ready yet" }
      val port = GlyphWebServer.start(context.applicationContext.assets)
      mapOf("url" to "http://127.0.0.1:$port", "port" to port)
    }
  }
}
