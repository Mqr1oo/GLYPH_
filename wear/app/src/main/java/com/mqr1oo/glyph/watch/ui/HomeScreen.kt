package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.Send
import androidx.compose.material.icons.filled.Email
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.LocationOn
import androidx.compose.material.icons.filled.Lock
import androidx.compose.material.icons.filled.Place
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Warning
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.LinearProgressIndicator
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Demo
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.GlyphState
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.formatDistance

@Composable
fun HomeScreen(nav: NavHostController) {
    val s = glyphState()
    val online = s.link == Link.ONLINE
    val lastSos = s.newSos

    GlyphList(
        edgeButton = {
            EdgeButton(
                onClick = { nav.navigate("reply") },
                buttonSize = EdgeButtonSize.Medium,
                enabled = online && !s.stealth,
            ) {
                Icon(Icons.AutoMirrored.Filled.Send, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(6.dp))
                Text("Message")
            }
        },
    ) { spec ->
        item {
            ListHeader(
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(Modifier.size(8.dp).clip(CircleShape).background(linkColor(s.link)))
                    Spacer(Modifier.width(6.dp))
                    Text(s.name.ifBlank { "GLYPH" }, maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
        }

        if (Glyph.demo && Demo.badge) item { Pill("DEMO", GlyphColors.Warn, Modifier.padding(bottom = 4.dp)) }

        if (!online) item { LinkCard(s, nav) }

        if (s.locked) {
            item {
                InfoCard {
                    Text("Not activated", style = MaterialTheme.typography.titleSmall)
                    Text(
                        "Open the GLYPH app on your phone once to activate it.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        }

        if (lastSos != null) {
            item {
                val mate = s.mates.firstOrNull { it.name == lastSos.sender }
                Button(
                    onClick = { nav.navigate("sos-alert") },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = MaterialTheme.colorScheme.errorContainer,
                        contentColor = MaterialTheme.colorScheme.onErrorContainer,
                        secondaryContentColor = MaterialTheme.colorScheme.onErrorContainer,
                        iconColor = GlyphColors.Danger,
                    ),
                    icon = { Icon(Icons.Filled.Warning, contentDescription = null) },
                    secondaryLabel = {
                        Text(if (mate?.located == true) "${formatDistance(mate.distM)} away" else lastSos.time, maxLines = 1)
                    },
                    label = { Text("${lastSos.sender.ifBlank { "Teammate" }} SOS", maxLines = 1, overflow = TextOverflow.Ellipsis) },
                )
            }
        }

        // The dashboard: to read at a glance. It opens nothing; every place
        // to go is one tile below, each to a different screen.
        if (online && s.ready) item { Dashboard(s) }

        item {
            val nearest = s.nearest
            TileRow {
                NavTile(
                    "Team",
                    when {
                        nearest != null -> "${nearest.name} ${formatDistance(nearest.distM)}"
                        s.mates.isNotEmpty() -> "${s.mates.size} heard"
                        else -> "No one yet"
                    },
                    GlyphColors.Accent, onClick = { nav.navigate("team") },
                ) { RadarIcon(GlyphColors.Accent, it) }
                NavTile(
                    "Messages",
                    if (s.unread > 0) "${s.unread} new" else "${s.messages.size}",
                    GlyphColors.Teal, onClick = { nav.navigate("messages") }, dot = s.unread > 0,
                ) { Icon(Icons.Filled.Email, contentDescription = null, tint = GlyphColors.Teal, modifier = it) }
            }
        }
        item {
            TileRow(Modifier.padding(top = 6.dp)) {
                NavTile("Ping", "Who hears me", GlyphColors.Ok, onClick = { nav.navigate("ping") }) {
                    PingIcon(GlyphColors.Ok, it)
                }
                NavTile("Controls", modeName(s.powerMode), GlyphColors.Warn, onClick = { nav.navigate("controls") }) {
                    KeysIcon(GlyphColors.Warn, it)
                }
            }
        }
        item {
            TileRow(Modifier.padding(top = 6.dp)) {
                NavTile("Books", "Read along", Color(0xFFBF5AF2), onClick = { nav.navigate("books") }) {
                    BookIcon(Color(0xFFBF5AF2), it)
                }
                NavTile("Status", if (s.battery >= 0) "${s.battery}%" else "GLYPH", GlyphColors.Label2, onClick = { nav.navigate("glyph") }) {
                    Icon(Icons.Filled.Info, contentDescription = null, tint = GlyphColors.Label2, modifier = it)
                }
            }
        }

        item {
            Button(
                onClick = { nav.navigate("sos") },
                modifier = Modifier.fillMaxWidth().padding(top = 6.dp).transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = if (s.sos != 0) ButtonDefaults.buttonColors(
                    containerColor = GlyphColors.Danger, contentColor = Color.White,
                    secondaryContentColor = Color.White, iconColor = Color.White,
                ) else ButtonDefaults.buttonColors(
                    containerColor = MaterialTheme.colorScheme.errorContainer,
                    contentColor = MaterialTheme.colorScheme.onErrorContainer,
                    secondaryContentColor = MaterialTheme.colorScheme.onErrorContainer,
                    iconColor = GlyphColors.Danger,
                ),
                icon = { Icon(Icons.Filled.Warning, contentDescription = null) },
                secondaryLabel = { Text(if (s.sos != 0) "On · tap to see" else "Hold to send", maxLines = 1) },
                label = { Text("SOS") },
            )
        }
    }
}

private val MODE_NAMES = arrayOf("Normal", "Eco", "Stealth", "Repeater")
fun modeName(mode: Int) = MODE_NAMES.getOrElse(mode) { "?" }

fun linkColor(link: Link): Color = when (link) {
    Link.ONLINE -> GlyphColors.Ok
    Link.CONNECTING, Link.PAIRING, Link.WAITING -> GlyphColors.Warn
    Link.OUTDATED, Link.FORGOTTEN, Link.PAIR_FAILED -> GlyphColors.Danger
    Link.OFF -> Color(0xFF8E8E93)
}

/** Battery, satellites, teammates, the team and the route, at a glance. */
@Composable
private fun Dashboard(s: GlyphState) {
    InfoCard {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceEvenly, verticalAlignment = Alignment.CenterVertically) {
            GlanceValue(if (s.battery >= 0) "${s.battery}%" else "–") {
                BatteryIcon(s.battery, s.charging, Modifier.size(width = 20.dp, height = 11.dp))
            }
            GlanceValue(if (s.fix) "${s.sats}" else "–") {
                Icon(
                    Icons.Filled.LocationOn, contentDescription = "Satellites", modifier = Modifier.size(15.dp),
                    tint = if (s.fix) GlyphColors.Ok else GlyphColors.Warn,
                )
            }
            GlanceValue("${s.mates.size}") { RadarIcon(GlyphColors.Accent, Modifier.size(15.dp)) }
        }
        Row(
            Modifier.fillMaxWidth().padding(top = 4.dp),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Icon(
                Icons.Filled.Lock, contentDescription = null, modifier = Modifier.size(11.dp),
                tint = if (s.secure) GlyphColors.Ok else GlyphColors.Warn,
            )
            Spacer(Modifier.width(4.dp))
            Text(
                s.team.ifBlank { "Team" } + when {
                    s.stealth -> " · STEALTH"
                    s.repeater -> " · REPEATER"
                    s.recording -> " · REC"
                    else -> ""
                },
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 1, overflow = TextOverflow.Ellipsis,
            )
        }
        s.route?.let { r ->
            val off = r.offM >= 50
            Row(Modifier.fillMaxWidth().padding(top = 8.dp), verticalAlignment = Alignment.CenterVertically) {
                Icon(
                    Icons.Filled.Place, contentDescription = null, modifier = Modifier.size(12.dp),
                    tint = if (off) GlyphColors.Warn else GlyphColors.Accent,
                )
                Spacer(Modifier.width(4.dp))
                Text(r.name, style = MaterialTheme.typography.labelSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            LinearProgressIndicator(
                progress = { if (r.totalM > 0) (1f - r.leftM.toFloat() / r.totalM).coerceIn(0f, 1f) else 0f },
                modifier = Modifier.fillMaxWidth().padding(vertical = 5.dp),
            )
            Text(
                if (off) "${formatDistance(r.offM)} off the route" else "${formatDistance(r.leftM)} left",
                style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                color = if (off) GlyphColors.Warn else MaterialTheme.colorScheme.onSurface,
                maxLines = 1,
            )
        }
    }
}

@Composable
private fun GlanceValue(value: String, icon: @Composable () -> Unit) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        Box(Modifier.height(16.dp), contentAlignment = Alignment.Center) { icon() }
        Text(value, style = MaterialTheme.typography.titleMedium.copy(fontWeight = FontWeight.SemiBold), maxLines = 1)
    }
}

/** The route: what is left, as a bar, and a warning when off it. */
@Composable
fun RouteCard(name: String, leftM: Int, totalM: Int, offM: Int, onClick: (() -> Unit)? = null) {
    InfoCard(modifier = Modifier.padding(top = 6.dp), onClick = onClick) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Icon(
                Icons.Filled.Place, contentDescription = null, modifier = Modifier.size(14.dp),
                tint = if (offM >= 50) GlyphColors.Warn else GlyphColors.Accent,
            )
            Spacer(Modifier.width(5.dp))
            Text(name, style = MaterialTheme.typography.labelMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
        LinearProgressIndicator(
            progress = { if (totalM > 0) (1f - leftM.toFloat() / totalM).coerceIn(0f, 1f) else 0f },
            modifier = Modifier.fillMaxWidth().padding(vertical = 6.dp),
        )
        Text(
            if (offM >= 50) "${formatDistance(offM)} off route" else "${formatDistance(leftM)} left",
            style = MaterialTheme.typography.labelSmall,
            color = if (offM >= 50) GlyphColors.Warn else MaterialTheme.colorScheme.onSurfaceVariant,
            maxLines = 1, overflow = TextOverflow.Ellipsis,
        )
    }
}

/** What the link is doing when it is not simply up, and what to do about it. */
@Composable
private fun LinkCard(s: GlyphState, nav: NavHostController) {
    val (title, text) = when (s.link) {
        Link.PAIRING -> "Pairing" to "Type the 6-digit code shown on GLYPH."
        Link.CONNECTING -> "Linking…" to "Keep GLYPH close."
        Link.WAITING -> "Waiting for GLYPH" to "Out of reach or asleep. The watch links again by itself."
        Link.OUTDATED -> "Update GLYPH" to "Its firmware has no watch link yet. Update it from the GLYPH phone app."
        Link.FORGOTTEN -> "GLYPH forgot this watch" to "Forget it here too, then find it again."
        Link.PAIR_FAILED -> "Pairing failed" to "Wrong code, or it took too long."
        else -> "Not linked" to "Tap to find your GLYPH."
    }
    InfoCard(
        onClick = {
            when (s.link) {
                Link.FORGOTTEN, Link.OFF -> nav.navigate("glyph")
                else -> Glyph.retry()
            }
        },
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(title, style = MaterialTheme.typography.titleSmall, color = linkColor(s.link), modifier = Modifier.weight(1f))
            if (s.link == Link.WAITING || s.link == Link.PAIR_FAILED) {
                Icon(Icons.Filled.Refresh, contentDescription = "Try again", modifier = Modifier.size(16.dp))
            }
        }
        Text(text, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}
