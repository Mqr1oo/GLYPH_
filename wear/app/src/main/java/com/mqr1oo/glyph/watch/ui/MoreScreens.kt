package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.LocationOn
import androidx.compose.material.icons.filled.Lock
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
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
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
                InfoCard {
                    Text(
                        if (s.stealth) "STEALTH mode: GLYPH's radio is silent."
                        else "Ask the team who hears you, and how well.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
            }
        }
        if (waiting && s.pongs.isEmpty()) {
            item {
                Column(Modifier.fillMaxWidth(), horizontalAlignment = Alignment.CenterHorizontally) {
                    CircularProgressIndicator(Modifier.size(28.dp))
                    Text("Listening…", style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 4.dp))
                }
            }
        }
        if (!waiting && s.pingAt > 0 && s.pongs.isEmpty()) {
            item {
                InfoCard {
                    Text(
                        "Nobody answered. Out of range, or their GLYPH is asleep.",
                        style = MaterialTheme.typography.bodySmall,
                        color = GlyphColors.Warn,
                        textAlign = TextAlign.Center,
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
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
                        maxLines = 1, overflow = TextOverflow.Ellipsis,
                    )
                },
                label = { Text("${p.name} · ${signalWords(p.rssi, p.snr)}", maxLines = 1, overflow = TextOverflow.Ellipsis) },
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

/** GLYPH itself: its readings, its team, the route, and the link. */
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
            ) { Text(s.name.ifBlank { "GLYPH" }, maxLines = 1, overflow = TextOverflow.Ellipsis) }
        }
        if (Glyph.demo && Demo.badge) item { Pill("DEMO", GlyphColors.Warn, Modifier.padding(bottom = 4.dp)) }

        // The readings, big
        item {
            TileRow {
                StatTile(if (s.battery >= 0) "${s.battery}%" else "–", if (s.charging) "Charging" else "Battery", GlyphColors.Ok) {
                    BatteryIcon(s.battery, s.charging, it.size(width = 22.dp, height = 12.dp))
                }
                StatTile(if (s.fix) "${s.sats}" else "–", if (s.fix) "Satellites" else "No fix", if (s.fix) GlyphColors.Ok else GlyphColors.Warn) {
                    Icon(Icons.Filled.LocationOn, contentDescription = null, tint = if (s.fix) GlyphColors.Ok else GlyphColors.Warn, modifier = it)
                }
            }
        }
        s.env?.let { e ->
            item {
                TileRow(Modifier.padding(top = 6.dp)) {
                    StatTile(String.format(Locale.US, "%.1f°", e.tempC), "Temp", GlyphColors.Warn) { ThermoIcon(GlyphColors.Warn, it) }
                    StatTile("${e.humidity}%", "Humidity", GlyphColors.Teal) { DropIcon(GlyphColors.Teal, it) }
                }
            }
        }

        // The team
        if (s.team.isNotBlank()) {
            item {
                InfoCard(Modifier.padding(top = 6.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        IconDisc(if (s.secure) GlyphColors.Ok else GlyphColors.Warn, size = 28) {
                            Icon(Icons.Filled.Lock, contentDescription = null, tint = if (s.secure) GlyphColors.Ok else GlyphColors.Warn, modifier = it)
                        }
                        Spacer(Modifier.width(8.dp))
                        Column {
                            Text(s.team, style = MaterialTheme.typography.titleSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
                            Text(
                                (if (s.secure) "Encrypted" else "Public") + if (s.powerMode != 0) " · " + modeName(s.powerMode) else "",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                                maxLines = 1, overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                }
            }
        }

        s.route?.let { r -> item { RouteCard(r.name, r.leftM, r.totalM, r.offM) } }

        if (s.recording) {
            item {
                InfoCard(Modifier.padding(top = 6.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        RecDot()
                        Spacer(Modifier.width(8.dp))
                        Column {
                            Text("Recording", style = MaterialTheme.typography.labelMedium, color = GlyphColors.Danger)
                            Text(
                                formatDistance(s.recM.toInt()),
                                style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                                maxLines = 1,
                            )
                            Text(
                                formatDuration(s.recS),
                                style = MaterialTheme.typography.bodyExtraSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                                maxLines = 1,
                            )
                        }
                    }
                }
            }
        }

        // The device
        item {
            InfoCard(Modifier.padding(top = 6.dp)) {
                if (s.fix) {
                    InfoRow("Position", String.format(Locale.US, "%.5f, %.5f", s.lat, s.lon), stacked = true)
                }
                s.env?.let { e ->
                    InfoRow("Health", if (e.health == "OK") "All good" else e.health, if (e.health == "OK") GlyphColors.Label2 else GlyphColors.Warn)
                    InfoRow("Card", if (e.sd) "In" else "None")
                    InfoRow("Running", formatDuration(e.uptimeS))
                }
                if (s.version.isNotBlank()) InfoRow("Firmware", s.version)
                InfoRow("Link", linkWords(s.link), linkColor(s.link))
            }
        }

        if (Glyph.demo) {
            item {
                Button(
                    onClick = {
                        Demo.stop()
                        nav.navigate("connect") { popUpTo(0) }
                    },
                    modifier = Modifier.fillMaxWidth().padding(top = 6.dp).transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { Icon(Icons.Filled.Close, contentDescription = null) },
                    label = { Text("Leave the demo", maxLines = 1) },
                )
            }
        } else {
            item {
                Button(
                    onClick = { Glyph.retry() },
                    modifier = Modifier.fillMaxWidth().padding(top = 6.dp).transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { Icon(Icons.Filled.Refresh, contentDescription = null) },
                    label = { Text("Link again", maxLines = 1) },
                )
            }
            item {
                Button(
                    onClick = { confirmForget = true },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.outlinedButtonColors(),
                    border = ButtonDefaults.outlinedButtonBorder(enabled = true),
                    icon = { Icon(Icons.Filled.Delete, contentDescription = null, tint = GlyphColors.Danger) },
                    label = { Text("Forget GLYPH", maxLines = 1) },
                )
            }
        }
        item {
            Text(
                "GLYPH Watch $appVersion",
                style = MaterialTheme.typography.bodyExtraSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(top = 6.dp),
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

fun linkWords(link: Link) = when (link) {
    Link.ONLINE -> "Linked"
    Link.WAITING -> "Waiting"
    Link.CONNECTING -> "Linking…"
    Link.PAIRING -> "Pairing"
    Link.OUTDATED -> "Update GLYPH"
    Link.FORGOTTEN -> "Forgotten"
    Link.PAIR_FAILED -> "Pairing failed"
    Link.OFF -> "Off"
}
