package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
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
    "Normal" to "Everything on",
    "Eco" to "Longer battery",
    "Stealth" to "Radio silent",
    "Repeater" to "Relays the team",
)

// GLYPH's pages, by the number its own shortcuts use.
private val PAGES = listOf(1 to "Map", 2 to "Messenger", 3 to "Clock", 4 to "Team", 5 to "Power", 7 to "Books")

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
                Text(
                    if (s.locked) "Activate GLYPH from the phone app first." else "GLYPH is not linked.",
                    style = MaterialTheme.typography.bodySmall,
                    color = GlyphColors.Warn,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 16.dp).transformedHeight(this, spec),
                )
            }
        }

        item {
            SwitchButton(
                checked = s.secure,
                onCheckedChange = { Glyph.setSecure(it) },
                enabled = online,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                secondaryLabel = { Text(if (s.secure) "Only the team reads" else "Anyone can read", maxLines = 1) },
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
                            s.recording -> "${formatDistance(s.recM.toInt())} · ${formatDuration(s.recS)}"
                            rec -> "Starting…"
                            else -> "Track to the card"
                        },
                        maxLines = 1,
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
        items(MODES.size) { i ->
            val (name, what) = MODES[i]
            RadioButton(
                selected = s.powerMode == i,
                onSelect = { if (s.powerMode != i) Glyph.setPower(i) },
                enabled = online,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                secondaryLabel = { Text(what, maxLines = 1) },
                label = { Text(name) },
            )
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
                modifier = Modifier.transformedHeight(this, spec),
            )
        }

        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Show on GLYPH", style = MaterialTheme.typography.titleSmall) }
        }
        items(PAGES.size) { i ->
            val (page, name) = PAGES[i]
            Button(
                onClick = { Glyph.goTo(page) },
                enabled = online,
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                label = { Text(name) },
            )
        }
    }
}
