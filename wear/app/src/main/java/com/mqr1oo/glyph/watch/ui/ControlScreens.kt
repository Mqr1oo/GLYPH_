package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.DateRange
import androidx.compose.material.icons.filled.Email
import androidx.compose.material.icons.filled.Place
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.style.TextOverflow
import androidx.wear.compose.material3.Icon
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.RadioButton
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.SwitchButton
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.TextButton
import androidx.wear.compose.material3.TextButtonDefaults
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.formatDistance
import com.mqr1oo.glyph.watch.formatDuration
import kotlinx.coroutines.delay

private val MODES = listOf(
    "Normal" to "All on",
    "Eco" to "Saver",
    "Stealth" to "Silent",
)

// GLYPH's pages, by the number its own shortcuts use.
private val PAGES = listOf(
    Triple(1, "Map", GlyphColors.Accent), Triple(2, "Messages", GlyphColors.Teal),
    Triple(3, "Clock", GlyphColors.Warn), Triple(4, "Team", GlyphColors.Ok),
    Triple(5, "Power", GlyphColors.Danger), Triple(7, "Books", Color(0xFFBF5AF2)),
)

@Composable
private fun pageIcon(page: Int, tint: Color, modifier: Modifier) = when (page) {
    1 -> Icon(Icons.Filled.Place, contentDescription = null, tint = tint, modifier = modifier)
    2 -> Icon(Icons.Filled.Email, contentDescription = null, tint = tint, modifier = modifier)
    3 -> Icon(Icons.Filled.DateRange, contentDescription = null, tint = tint, modifier = modifier)
    4 -> RadarIcon(tint, modifier)
    5 -> BatteryIcon(80, false, modifier)
    else -> BookIcon(tint, modifier)
}

/** What the phone app can change on GLYPH, from the wrist. */
@Composable
fun ControlsScreen() {
    val s = glyphState()
    val online = s.link == Link.ONLINE && s.ready && !s.locked
    // Recording only shows on the next status tick; until then the switch
    // shows what was asked, and gives up after a while if GLYPH did not follow.
    var recAsked by remember { mutableStateOf<Boolean?>(null) }
    LaunchedEffect(s.recording) { recAsked = null }
    LaunchedEffect(recAsked) {
        if (recAsked != null) {
            delay(12_000)
            recAsked = null
        }
    }

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Controls") }
        }
        if (!online) {
            item {
                InfoCard {
                    Text(
                        if (s.locked) "Activate GLYPH from the phone app first." else "GLYPH is not linked.",
                        style = MaterialTheme.typography.bodySmall,
                        color = GlyphColors.Warn,
                        textAlign = TextAlign.Center,
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
            }
        }

        item {
            SwitchButton(
                checked = s.secure,
                onCheckedChange = { Glyph.setSecure(it) },
                enabled = online,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                secondaryLabel = { Text(if (s.secure) "Team only" else "Public", maxLines = 1) },
                label = { Text("Encryption") },
            )
        }
        item {
            val rec = recAsked ?: s.recording
            SwitchButton(
                checked = rec,
                onCheckedChange = {
                    recAsked = it
                    Glyph.setRecording(it)
                },
                enabled = online,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                secondaryLabel = {
                    Text(
                        when {
                            s.recording -> formatDistance(s.recM.toInt())
                            rec -> "Starting…"
                            else -> "To the card"
                        },
                        maxLines = 1, overflow = TextOverflow.Ellipsis,
                    )
                },
                label = { Text("Record track") },
            )
        }

        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Mode", style = MaterialTheme.typography.titleSmall) }
        }
        // Every GLYPH relays in Normal and Eco: there is no relay mode.
        for (row in MODES.indices.chunked(2)) {
            item {
                TileRow(if (row.first() > 0) Modifier.padding(top = 6.dp) else Modifier) {
                    for (i in row) {
                        val (name, what) = MODES[i]
                        ChoiceTile(name, what, selected = s.powerMode == i, enabled = online) {
                            if (s.powerMode != i) Glyph.setPower(i)
                        }
                    }
                }
            }
        }

        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("GLYPH's buttons", style = MaterialTheme.typography.titleSmall) }
        }
        item {
            Row(
                Modifier.fillMaxWidth().transformedHeight(this, spec),
                horizontalArrangement = Arrangement.spacedBy(8.dp, androidx.compose.ui.Alignment.CenterHorizontally),
            ) {
                for (key in listOf("A", "B", "C")) {
                    TextButton(
                        onClick = { Glyph.press(key) },
                        onLongClick = { Glyph.press(key + "L") },
                        onLongClickLabel = "Hold $key",
                        enabled = online,
                        colors = TextButtonDefaults.filledTonalTextButtonColors(),
                    ) { Text(key, style = MaterialTheme.typography.titleMedium) }
                }
            }
        }
        item {
            Text(
                "Tap to press, hold to hold.",
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center,
                modifier = Modifier.fillMaxWidth().padding(top = 2.dp),
            )
        }

        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Show on GLYPH", style = MaterialTheme.typography.titleSmall) }
        }
        for (row in 0 until PAGES.size / 2) {
            item {
                TileRow(if (row > 0) Modifier.padding(top = 6.dp) else Modifier) {
                    for (i in row * 2..row * 2 + 1) {
                        val (page, name, tint) = PAGES[i]
                        NavTile(name, null, tint, onClick = { Glyph.goTo(page) }, enabled = online) { pageIcon(page, tint, it) }
                    }
                }
            }
        }
    }
}
