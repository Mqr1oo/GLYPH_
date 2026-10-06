package com.mqr1oo.glyph.watch.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.Send
import androidx.compose.material.icons.filled.Email
import androidx.compose.material.icons.filled.LocationOn
import androidx.compose.material.icons.filled.Lock
import androidx.compose.material.icons.filled.Place
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Warning
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.foundation.background
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.navigation.NavHostController
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.Card
import androidx.wear.compose.material3.CardDefaults
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.ListHeader
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.GlyphState
import com.mqr1oo.glyph.watch.Kind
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

        if (Glyph.demo) {
            item {
                Text(
                    "Demo: a sample team. Leave it in Status.",
                    style = MaterialTheme.typography.labelSmall,
                    color = GlyphColors.Warn,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.padding(horizontal = 18.dp).transformedHeight(this, spec),
                )
            }
        }

        if (!online) {
            item {
                LinkCard(s, Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec), nav)
            }
        }

        if (s.locked) {
            item {
                Card(
                    onClick = {},
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                ) {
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
                        val mate = s.mates.firstOrNull { it.name == lastSos.sender }
                        Text(
                            if (mate?.located == true) "${formatDistance(mate.distM)} away · ${lastSos.time}" else lastSos.time,
                            maxLines = 1,
                        )
                    },
                    label = { Text("${lastSos.sender.ifBlank { "A teammate" }} SOS", maxLines = 1) },
                )
            }
        }

        if (online && s.ready) {
            item {
                StatusCard(s, Modifier.fillMaxWidth().transformedHeight(this, spec), SurfaceTransformation(spec)) {
                    nav.navigate("glyph")
                }
            }
        }

        item {
            val nearest = s.nearest
            Button(
                onClick = { nav.navigate("team") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = { RadarIcon(MaterialTheme.colorScheme.primary, Modifier.size(22.dp)) },
                secondaryLabel = {
                    Text(
                        when {
                            s.mates.isEmpty() -> "No one heard yet"
                            nearest != null -> "${nearest.name} ${formatDistance(nearest.distM)}" +
                                if (s.mates.size > 1) " · +${s.mates.size - 1}" else ""
                            else -> "${s.mates.size} heard, no position"
                        },
                        maxLines = 1, overflow = TextOverflow.Ellipsis,
                    )
                },
                label = { Text("Team") },
            )
        }

        item {
            val last = s.messages.lastOrNull()
            Button(
                onClick = { nav.navigate("messages") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = {
                    Box {
                        Icon(Icons.Filled.Email, contentDescription = null)
                        if (s.unread > 0) {
                            Box(
                                Modifier.align(Alignment.TopEnd).size(9.dp).clip(CircleShape)
                                    .background(GlyphColors.Danger),
                            )
                        }
                    }
                },
                secondaryLabel = {
                    Text(
                        when {
                            s.unread > 0 -> "${s.unread} new"
                            last != null -> last.text
                            else -> "Nothing yet"
                        },
                        maxLines = 1, overflow = TextOverflow.Ellipsis,
                    )
                },
                label = { Text("Messages") },
            )
        }

        s.route?.let { r ->
            item {
                Button(
                    onClick = { nav.navigate("glyph") },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = {
                        Icon(
                            Icons.Filled.Place, contentDescription = null,
                            tint = if (r.offM >= 50) GlyphColors.Warn else MaterialTheme.colorScheme.primary,
                        )
                    },
                    secondaryLabel = {
                        Text(
                            if (r.offM >= 50) "${formatDistance(r.offM)} off route" else r.name,
                            maxLines = 1, overflow = TextOverflow.Ellipsis,
                        )
                    },
                    label = { Text("${formatDistance(r.leftM)} left") },
                )
            }
        }

        item {
            Button(
                onClick = { nav.navigate("ping") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = { PingIcon(MaterialTheme.colorScheme.secondary, Modifier.size(22.dp)) },
                secondaryLabel = { Text("Ping the team", maxLines = 1) },
                label = { Text("Who hears me?") },
            )
        }

        item {
            Button(
                onClick = { nav.navigate("sos") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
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

        item {
            Button(
                onClick = { nav.navigate("controls") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = { KeysIcon(MaterialTheme.colorScheme.primary, Modifier.size(22.dp)) },
                secondaryLabel = { Text("Mode, buttons, pages", maxLines = 1) },
                label = { Text("Controls") },
            )
        }

        item {
            Button(
                onClick = { nav.navigate("books") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.filledTonalButtonColors(),
                icon = { BookIcon(MaterialTheme.colorScheme.primary, Modifier.size(22.dp)) },
                secondaryLabel = { Text("Read with GLYPH", maxLines = 1) },
                label = { Text("Books") },
            )
        }

        item {
            Button(
                onClick = { nav.navigate("glyph") },
                modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                transformation = SurfaceTransformation(spec),
                colors = ButtonDefaults.outlinedButtonColors(),
                border = ButtonDefaults.outlinedButtonBorder(enabled = true),
                icon = { Icon(Icons.Filled.Settings, contentDescription = null) },
                label = { Text("Status") },
                secondaryLabel = { Text("Sensors and link", maxLines = 1) },
            )
        }
    }
}

fun linkColor(link: Link): Color = when (link) {
    Link.ONLINE -> GlyphColors.Ok
    Link.CONNECTING, Link.PAIRING, Link.WAITING -> GlyphColors.Warn
    Link.OUTDATED, Link.FORGOTTEN, Link.PAIR_FAILED -> GlyphColors.Danger
    Link.OFF -> Color(0xFF8E8E93)
}

/** Battery, satellites and the team's mode, in one glance. */
@Composable
private fun StatusCard(
    s: GlyphState,
    modifier: Modifier,
    transformation: SurfaceTransformation,
    onClick: () -> Unit,
) {
    Card(
        onClick = onClick,
        modifier = modifier,
        transformation = transformation,
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainerLow),
    ) {
        Row(
            Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceEvenly,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                BatteryIcon(s.battery, s.charging, Modifier.size(width = 20.dp, height = 12.dp))
                Spacer(Modifier.width(4.dp))
                Text(if (s.battery >= 0) "${s.battery}%" else "–", style = MaterialTheme.typography.labelMedium)
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Icon(
                    Icons.Filled.LocationOn, contentDescription = null, modifier = Modifier.size(14.dp),
                    tint = if (s.fix) GlyphColors.Ok else GlyphColors.Warn,
                )
                Spacer(Modifier.width(2.dp))
                Text(if (s.fix) "${s.sats}" else "No fix", style = MaterialTheme.typography.labelMedium)
            }
        }
        Row(
            Modifier.fillMaxWidth().padding(top = 4.dp),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Icon(
                Icons.Filled.Lock, contentDescription = null, modifier = Modifier.size(12.dp),
                tint = if (s.secure) GlyphColors.Ok else GlyphColors.Warn,
            )
            Spacer(Modifier.width(4.dp))
            Text(
                (if (s.secure) "" else "Public · ") + s.team.ifBlank { "Team" } + when {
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
    }
}

/** What the link is doing when it is not simply up, and what to do about it. */
@Composable
private fun LinkCard(s: GlyphState, modifier: Modifier, transformation: SurfaceTransformation, nav: NavHostController) {
    val (title, text) = when (s.link) {
        Link.PAIRING -> "Pairing" to "Type the 6-digit code shown on GLYPH."
        Link.CONNECTING -> "Linking…" to "Keep GLYPH close."
        Link.WAITING -> "Waiting for GLYPH" to "Out of reach or asleep. The watch links again by itself."
        Link.OUTDATED -> "Update GLYPH" to "Its firmware has no watch link yet. Update it from the GLYPH phone app."
        Link.FORGOTTEN -> "GLYPH forgot this watch" to "Forget it here too, then find it again."
        Link.PAIR_FAILED -> "Pairing failed" to "Wrong code, or it took too long."
        else -> "Not linked" to "Tap to find your GLYPH."
    }
    Card(
        onClick = {
            when (s.link) {
                Link.FORGOTTEN, Link.OFF -> nav.navigate("glyph")
                else -> Glyph.retry()
            }
        },
        modifier = modifier,
        transformation = transformation,
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceContainer),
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
