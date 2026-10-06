package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.AlertDialog
import androidx.wear.compose.material3.AlertDialogDefaults
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Demo
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.formatDistance
import com.mqr1oo.glyph.watch.formatDuration
import com.mqr1oo.glyph.watch.signalWords
import kotlinx.coroutines.delay
import java.util.Locale

/** Who hears GLYPH right now, and how well. Their positions come back with the answers. */
@Composable
fun PingScreen() {
    val s = glyphState()
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(s.pingAt) {
        while (true) {
            now = System.currentTimeMillis()
            delay(1000)
        }
    }
    val waiting = s.pingAt > 0 && now - s.pingAt < 20_000
    val online = s.link == Link.ONLINE && !s.stealth

    GlyphList(
        edgeButton = {
            EdgeButton(onClick = { Glyph.ping() }, buttonSize = EdgeButtonSize.Medium, enabled = online && !waiting) {
                Text(if (s.pingAt == 0L) "Ping" else "Again")
            }
        },
    ) { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text("Who hears me?") }
        }
        if (s.pingAt == 0L) {
            item {
                Text(
                    if (s.stealth) "STEALTH mode: GLYPH's radio is silent."
                    else "GLYPH asks the team to answer. Each answer says how well it was heard and where they are.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 14.dp).transformedHeight(this, spec),
                )
            }
        }
        if (waiting && s.pongs.isEmpty()) {
            item {
                Column(
                    Modifier.fillMaxWidth().transformedHeight(this, spec),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    CircularProgressIndicator(Modifier.size(28.dp))
                    Text("Listening…", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 4.dp))
                }
            }
        }
        if (!waiting && s.pingAt > 0 && s.pongs.isEmpty()) {
            item {
                Text(
                    "Nobody answered. Out of range, or their GLYPH is asleep.",
                    style = MaterialTheme.typography.bodySmall,
                    color = GlyphColors.Warn,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 14.dp).transformedHeight(this, spec),
                )
            }
        }
        items(s.pongs.size) { i ->
            val p = s.pongs[i]
            val mate = s.mates.firstOrNull { it.name == p.name }
            Button(
                onClick = {},
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = { PingIcon(signalColor(p.snr), Modifier.size(22.dp)) },
                secondaryLabel = {
                    Text(
                        "${p.rssi} dBm · ${String.format(Locale.US, "%.0f", p.snr)} dB" +
                            (mate?.takeIf { it.located }?.let { " · " + formatDistance(it.distM) } ?: ""),
                        maxLines = 1,
                    )
                },
                label = { Text("${p.name} · ${signalWords(p.rssi, p.snr)}", maxLines = 1) },
            )
        }
    }
}

private fun signalColor(snr: Float) = when {
    snr >= 5f -> GlyphColors.Ok
    snr >= -5f -> GlyphColors.Teal
    snr >= -12f -> GlyphColors.Warn
    else -> GlyphColors.Danger
}

private val POWER_NAMES = arrayOf("Normal", "Eco", "Stealth", "Repeater")

/** GLYPH itself: what it is, how it is, and the link. */
@Composable
fun GlyphScreen(nav: NavHostController) {
    val s = glyphState()
    val context = LocalContext.current
    var confirmForget by remember { mutableStateOf(false) }
    val appVersion = remember { context.packageManager.getPackageInfo(context.packageName, 0).versionName }

    GlyphList { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) { Text(s.name.ifBlank { "GLYPH" }) }
        }
        val rows = buildList {
            if (s.battery >= 0) add("Battery" to "${s.battery}%" + if (s.charging) " · charging" else "")
            add("GPS" to if (s.fix) "${s.sats} satellites" else "No fix · ${s.sats} sat.")
            if (s.fix) add("Position" to String.format(Locale.US, "%.5f, %.5f", s.lat, s.lon))
            if (s.team.isNotBlank()) add("Team" to s.team + if (s.secure) " · encrypted" else " · public")
            add("Mode" to POWER_NAMES.getOrElse(s.powerMode) { "?" })
            if (s.recording) add("Recording" to "${formatDistance(s.recM.toInt())} · ${formatDuration(s.recS)}")
            s.route?.let { add("Route" to "${it.name}: ${formatDistance(it.leftM)} of ${formatDistance(it.totalM)} left") }
            s.env?.let { e ->
                add("Weather" to String.format(Locale.US, "%.1f °C · %d%% humidity", e.tempC, e.humidity))
                add("Health" to if (e.health == "OK") "All good" else e.health)
                add("Card" to if (e.sd) "In" else "None")
                add("Running" to formatDuration(e.uptimeS))
            }
            if (s.version.isNotBlank()) add("Firmware" to s.version)
            add("Link" to when (s.link) {
                Link.ONLINE -> "Linked"
                Link.WAITING -> "Waiting for GLYPH"
                Link.CONNECTING -> "Linking…"
                Link.PAIRING -> "Pairing"
                Link.OUTDATED -> "Needs a firmware update"
                Link.FORGOTTEN -> "GLYPH forgot this watch"
                Link.PAIR_FAILED -> "Pairing failed"
                Link.OFF -> "Off"
            })
        }
        items(rows.size) { i ->
            val (k, v) = rows[i]
            // No morphing: two lines of text squeezed at the edges run into the next row.
            Column(
                Modifier.fillMaxWidth().padding(horizontal = 24.dp, vertical = 3.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                Text(k, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
                Text(v, style = MaterialTheme.typography.bodyMedium, textAlign = TextAlign.Center)
            }
        }
        if (Glyph.demo) {
            item {
                Button(
                    onClick = {
                        Demo.stop()
                        nav.navigate("connect") { popUpTo(0) }
                    },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { Icon(Icons.Filled.Close, contentDescription = null) },
                    secondaryLabel = { Text("Find a real GLYPH", maxLines = 1) },
                    label = { Text("Leave the demo") },
                )
            }
        } else item {
            Button(
                onClick = { Glyph.retry() },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = { Icon(Icons.Filled.Refresh, contentDescription = null) },
                label = { Text("Link again") },
            )
        }
        if (!Glyph.demo) item {
            Button(
                onClick = { confirmForget = true },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.outlinedButtonColors(),
                border = ButtonDefaults.outlinedButtonBorder(enabled = true),
                icon = { Icon(Icons.Filled.Delete, contentDescription = null, tint = GlyphColors.Danger) },
                label = { Text("Forget this GLYPH") },
            )
        }
        item {
            Text(
                "GLYPH Watch $appVersion",
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(top = 6.dp).transformedHeight(this, spec),
            )
        }
    }

    AlertDialog(
        visible = confirmForget,
        onDismissRequest = { confirmForget = false },
        title = { Text("Forget GLYPH?") },
        text = { Text("The watch stops linking to it. To pair again, also remove GLYPH from the watch's Bluetooth settings.") },
        confirmButton = {
            AlertDialogDefaults.ConfirmButton(onClick = {
                confirmForget = false
                Glyph.forget(context)
                nav.navigate("connect") { popUpTo(0) }
            })
        },
        dismissButton = {
            AlertDialogDefaults.DismissButton(onClick = { confirmForget = false }) {
                Icon(Icons.Filled.Close, contentDescription = "Cancel")
            }
        },
    )
}
