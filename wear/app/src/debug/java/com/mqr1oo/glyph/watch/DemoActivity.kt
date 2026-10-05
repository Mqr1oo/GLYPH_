package com.mqr1oo.glyph.watch

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.os.Handler
import android.os.Looper

/**
 * Debug builds only: fills the app with a made-up team and answers like
 * GLYPH would, to try the screens without a GLYPH.
 *   adb shell am start -n com.mqr1oo.glyph.watch/.DemoActivity --es screen team
 */
class DemoActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val main = Handler(Looper.getMainLooper())
        if (!Glyph.demo) {
            Glyph.demoSend = { line -> answer(line, main); true }
            Glyph.onLink(Link.ONLINE)
            SAMPLE.forEach(Glyph::onLine)
        }
        startActivity(
            Intent(this, MainActivity::class.java)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP)
                .putExtra(MainActivity.EXTRA_SCREEN, intent.getStringExtra(MainActivity.EXTRA_SCREEN)),
        )
        finish()
    }

    private fun answer(line: String, main: Handler) {
        when {
            line.startsWith("W_SEND:") -> {
                main.postDelayed({ Glyph.onLine("W_MSG:out|--:--|ANA: " + line.substring(7)) }, 400)
                main.postDelayed({ Glyph.onLine("W_ACK:LEO") }, 2500)
            }
            line == "W_SOS:1" -> main.postDelayed({ Glyph.onLine("W_SOS:1|1") }, 300)
            line == "W_SOS:0" -> main.postDelayed({ Glyph.onLine("W_SOS:0|1") }, 300)
            line == "W_PING" -> {
                main.postDelayed({ Glyph.onLine("W_PONG:LEO|-96|6.5") }, 1800)
                main.postDelayed({ Glyph.onLine("W_PONG:MIRA|-118|-9.0") }, 3200)
            }
            line.startsWith("W_PWR:") -> {
                power = line.substring(6).toIntOrNull() ?: 0
                main.postDelayed({ Glyph.onLine(hello()) }, 300)
            }
            line.startsWith("W_SEC:") -> {
                secure = line.endsWith("1")
                main.postDelayed({ Glyph.onLine(hello()) }, 300)
            }
            line.startsWith("W_REC:") -> {
                val rec = if (line.endsWith("1")) "1|0|0" else "0|0|0"
                main.postDelayed({ Glyph.onLine("W_ST:78|0|11|1|46.61250|12.29580|14:06|0|0|$rec") }, 1500)
            }
            line == "W_BOOKS" -> main.postDelayed({
                BOOKS.forEachIndexed { i, b -> Glyph.onLine("W_BOOK:$i|${BOOKS.size}|$b") }
            }, 600)
            line.startsWith("W_OPEN:") -> {
                page = 0
                main.postDelayed({ sendPage() }, 700)
            }
            line == "W_KEY:C" && page < PAGES.size - 1 -> { page++; main.postDelayed({ sendPage() }, 400) }
            line == "W_KEY:A" && page > 0 -> { page--; main.postDelayed({ sendPage() }, 400) }
        }
    }

    private fun hello() = "W_HI:1|ANA|ALPHA|05.10.26|${if (secure) 1 else 0}|$power"

    private fun sendPage() {
        Glyph.onLine("W_PAGE:${page * 100 / PAGES.size}|${BOOKS[0]}")
        PAGES[page].chunked(180).forEach { Glyph.onLine("W_TXT:$it") }
        Glyph.onLine("W_PEND")
    }

    private companion object {
        var power = 0
        var secure = true
        var page = 0

        val BOOKS = listOf("Field Notes", "Knots and Hitches", "Night Sky Guide")
        val PAGES = listOf(
            "Day one. The path climbs through larch and stone, and the valley falls away behind us.\n" +
                "By noon the hut is a red speck above the scree. We stop at the stream, fill the bottles " +
                "and check the map: two more hours if the weather holds.",
            "The clouds came in from the west after lunch. We counted five minutes between the flash " +
                "and the thunder, then three, and turned back to the last saddle.\n" +
                "Nobody spoke much on the way down. The hut stove was warm.",
        )

        val SAMPLE = listOf(
            "W_HI:1|ANA|ALPHA|05.10.26|1|0",
            "W_ST:78|0|11|1|46.61250|12.29580|14:05|0|0|1|6420|7260",
            "W_MATE:0|3|320|48|45|LEO",
            "W_MATE:1|3|1450|205|540|MIRA",
            "W_MATE:2|3|2900|300|2400|TOM",
            "W_ROUTE:Tre Cime loop|9800|3600|20",
            "W_LOG:sos|13:12|TOM SOS! LAT:46.60110 LON:12.27830 BAT:41%",
            "W_LOG:in|13:41|LEO: at the hut, coffee?",
            "W_LOG:out|13:43|ANA: on my way",
            "W_LOG:in|13:58|MIRA: taking a break",
            "W_ENV:14.5|62|OK|1|7260",
            "W_END",
        )
    }
}
