package com.mqr1oo.glyph.watch.ui

import android.Manifest
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Search
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import androidx.wear.compose.material3.Button
import androidx.wear.compose.material3.ButtonDefaults
import androidx.wear.compose.material3.CircularProgressIndicator
import androidx.wear.compose.material3.CompactButton
import androidx.wear.compose.material3.EdgeButton
import androidx.wear.compose.material3.EdgeButtonSize
import androidx.wear.compose.material3.Icon
import androidx.wear.compose.material3.MaterialTheme
import androidx.wear.compose.material3.SurfaceTransformation
import androidx.wear.compose.material3.Text
import androidx.wear.compose.material3.lazy.transformedHeight
import com.mqr1oo.glyph.watch.Demo
import com.mqr1oo.glyph.watch.Found
import com.mqr1oo.glyph.watch.Glyph
import com.mqr1oo.glyph.watch.Link
import com.mqr1oo.glyph.watch.R
import com.mqr1oo.glyph.watch.Scanner
import kotlinx.coroutines.delay

val NEEDED_PERMISSIONS = arrayOf(
    Manifest.permission.BLUETOOTH_SCAN,
    Manifest.permission.BLUETOOTH_CONNECT,
    Manifest.permission.POST_NOTIFICATIONS,
)

fun hasLinkPermissions(context: Context) = arrayOf(
    Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT,
).all { ContextCompat.checkSelfPermission(context, it) == PackageManager.PERMISSION_GRANTED }

/** First run: find the GLYPH nearby, pair with the code it shows, done. */
@Composable
fun ConnectScreen(onLinked: () -> Unit) {
    val context = LocalContext.current
    val s = glyphState()
    val scanner = remember { Scanner(context) }
    val found = remember { mutableStateListOf<Found>() }
    var scanning by remember { mutableStateOf(false) }
    var chosen by remember { mutableStateOf<String?>(null) }
    var denied by remember { mutableStateOf(false) }
    val adapter = remember { context.getSystemService(BluetoothManager::class.java).adapter }
    var btOn by remember { mutableStateOf(adapter?.isEnabled == true) }

    val enableBt = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) {
        btOn = adapter?.isEnabled == true
    }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        denied = !hasLinkPermissions(context)
        if (!denied) { found.clear(); scanning = true }
    }

    fun search() {
        chosen = null
        when {
            !hasLinkPermissions(context) -> ask.launch(NEEDED_PERMISSIONS)
            adapter?.isEnabled != true -> enableBt.launch(Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE))
            else -> { found.clear(); scanning = true }
        }
    }

    // Twenty seconds of looking, then the list stays as found.
    DisposableEffect(scanning) {
        if (scanning) {
            scanner.start { f ->
                val i = found.indexOfFirst { it.address == f.address }
                if (i >= 0) found[i] = f else found.add(f)
            }
        }
        onDispose { scanner.stop() }
    }
    LaunchedEffect(scanning) {
        if (scanning) { delay(20_000); scanning = false }
    }
    LaunchedEffect(s.link, chosen) {
        if (chosen != null && s.link == Link.ONLINE) onLinked()
    }

    val canSearch = !scanning && (chosen == null || s.link in setOf(Link.PAIR_FAILED, Link.OUTDATED, Link.FORGOTTEN, Link.OFF))

    // The search is a plain button in the list rather than an edge button:
    // on a small watch an edge button stays folded until the list is
    // scrolled to its end, and this screen's main action must show at once.
    GlyphList { spec ->
        item {
            // Plain text does not morph at the edges: squeezed, it would run
            // into the next line.
            Row(
                Modifier.fillMaxWidth().padding(top = 4.dp),
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Image(painterResource(R.mipmap.ic_launcher_foreground), contentDescription = null, modifier = Modifier.size(30.dp))
                Spacer(Modifier.width(6.dp))
                Text("GLYPH Watch", style = MaterialTheme.typography.titleMedium, maxLines = 1)
            }
        }

        val status: String? = when {
            denied -> "The watch needs Bluetooth permission to find GLYPH."
            !btOn && !scanning -> "Bluetooth is off."
            chosen != null -> when (s.link) {
                Link.PAIRING -> "Type the 6-digit code shown on GLYPH."
                Link.CONNECTING, Link.WAITING -> "Linking…"
                Link.OUTDATED -> "This GLYPH needs a firmware update for the watch. Update it from the GLYPH phone app."
                Link.PAIR_FAILED -> "Pairing failed: wrong code or too slow. Try again."
                Link.FORGOTTEN -> "Remove GLYPH in the watch's Bluetooth settings, then search again."
                else -> null
            }
            scanning && found.isEmpty() -> "Looking for GLYPH…"
            !scanning && found.isEmpty() -> "Turn GLYPH on and keep it close."
            else -> null
        }
        if (status != null) {
            item {
                Text(
                    status,
                    style = MaterialTheme.typography.bodySmall,
                    color = if (chosen != null && s.link in setOf(Link.OUTDATED, Link.PAIR_FAILED, Link.FORGOTTEN)) GlyphColors.Warn
                    else MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp),
                )
            }
        }
        if ((scanning && found.isEmpty()) || (chosen != null && s.link in setOf(Link.CONNECTING, Link.PAIRING, Link.WAITING))) {
            item {
                CircularProgressIndicator(Modifier.size(30.dp).transformedHeight(this, spec))
            }
        }
        if (chosen == null || canSearch) {
            item {
                Button(
                    onClick = { search() },
                    enabled = canSearch,
                    modifier = Modifier.fillMaxWidth().padding(top = 2.dp).transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    icon = { Icon(Icons.Filled.Search, contentDescription = null) },
                    label = { Text(if (found.isEmpty()) "Find GLYPH" else "Search again", maxLines = 1) },
                )
            }
        }
        if (chosen == null) {
            items(found.size) { i ->
                val f = found[i]
                Button(
                    onClick = {
                        scanning = false
                        chosen = f.address
                        Glyph.choose(context, f.address, f.pairing)
                    },
                    modifier = Modifier.fillMaxWidth().transformedHeight(this, spec),
                    transformation = SurfaceTransformation(spec),
                    colors = ButtonDefaults.filledTonalButtonColors(),
                    icon = { RadarIcon(MaterialTheme.colorScheme.primary, Modifier.size(20.dp)) },
                    secondaryLabel = {
                        Text(
                            (if (f.rssi > -60) "Right here" else if (f.rssi > -80) "Close" else "Far") +
                                " · ${f.address.takeLast(5)}",
                            maxLines = 1,
                        )
                    },
                    label = { Text("GLYPH") },
                )
            }
            // A small, single-line way in without a GLYPH, under the search.
            item {
                Box(Modifier.fillMaxWidth().padding(top = 6.dp, bottom = 4.dp), contentAlignment = Alignment.Center) {
                    CompactButton(
                        onClick = {
                            scanning = false
                            Demo.start()
                            onLinked()
                        },
                        colors = ButtonDefaults.outlinedButtonColors(),
                        border = ButtonDefaults.outlinedButtonBorder(enabled = true),
                        label = { Text("Try the demo", maxLines = 1) },
                    )
                }
            }
        }
    }
}
