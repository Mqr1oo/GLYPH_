package com.mqr1oo.glyph.watch

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Handler
import android.os.Looper
import androidx.core.content.ContextCompat
import java.util.UUID

/**
 * The Bluetooth link to one GLYPH, on its watch characteristics (a service of
 * their own, next to the phone's: Arduino/ble_phone.ino). Pairs with the
 * 6-digit code GLYPH shows, keeps the link, and comes back by itself when
 * GLYPH wakes or walks back into range. Every callback is moved to the main
 * thread, so nothing here needs locking.
 */
@SuppressLint("MissingPermission")   // LinkService starts only once the permissions are granted
class GlyphLink(
    private val context: Context,
    private val onLine: (String) -> Unit,
    private val onLink: (Link) -> Unit,
) {
    companion object {
        val SERVICE: UUID = UUID.fromString("6E400010-B5A3-F393-E0A9-E50E24DCCA9E")
        val RX: UUID = UUID.fromString("6E400011-B5A3-F393-E0A9-E50E24DCCA9E")
        val TX: UUID = UUID.fromString("6E400012-B5A3-F393-E0A9-E50E24DCCA9E")
        val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

        // Refusals that mean "pair first" (or "the pairing is gone").
        private val AUTH_ERRORS = setOf(5, 8, 15, 137)
    }

    private val adapter = context.getSystemService(BluetoothManager::class.java)?.adapter
    private val main = Handler(Looper.getMainLooper())
    private var device: BluetoothDevice? = null
    private var gatt: BluetoothGatt? = null
    private var rx: BluetoothGattCharacteristic? = null
    private val queue = ArrayDeque<ByteArray>()
    private var writing = false
    private var wanted = false
    private var pairing = false
    private var everOnline = false
    private var cacheRefreshed = false   // this link already asked for GLYPH's services afresh
    private var state = Link.OFF

    private val bondReceiver = object : BroadcastReceiver() {
        override fun onReceive(c: Context, intent: Intent) {
            val dev = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java) ?: return
            if (dev.address != device?.address) return
            val bond = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE)
            val before = intent.getIntExtra(BluetoothDevice.EXTRA_PREVIOUS_BOND_STATE, BluetoothDevice.BOND_NONE)
            when {
                bond == BluetoothDevice.BOND_BONDED && pairing -> {
                    pairing = false
                    // Paired: carry on where the refusal stopped us.
                    val g = gatt
                    if (g != null) subscribe(g) else open(autoConnect = false)
                }
                bond == BluetoothDevice.BOND_NONE && before == BluetoothDevice.BOND_BONDING && pairing -> {
                    pairing = false
                    set(Link.PAIR_FAILED)
                }
            }
        }
    }

    init {
        ContextCompat.registerReceiver(
            context, bondReceiver, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED),
            ContextCompat.RECEIVER_NOT_EXPORTED,
        )
    }

    /** Link to GLYPH at [address]; [pairFirst] when it asks for a code (its advertisement says). */
    fun start(address: String, pairFirst: Boolean) {
        val dev = runCatching { adapter?.getRemoteDevice(address) }.getOrNull() ?: run {
            set(Link.OFF)   // no Bluetooth on this watch, or a bad address
            return
        }
        wanted = true
        device = dev
        if (pairFirst && dev.bondState == BluetoothDevice.BOND_NONE) pair() else open(autoConnect = false)
    }

    fun stop() {
        wanted = false
        main.removeCallbacksAndMessages(null)
        closeGatt()
        set(Link.OFF)
    }

    fun release() {
        stop()
        runCatching { context.unregisterReceiver(bondReceiver) }
    }

    /** Try again now, after a failed pairing or a long wait. */
    fun retry() {
        val dev = device ?: return
        wanted = true
        closeGatt()
        start(dev.address, dev.bondState == BluetoothDevice.BOND_NONE)
    }

    fun send(line: String): Boolean {
        if (state != Link.ONLINE) return false
        queue.addLast(line.toByteArray(Charsets.UTF_8))
        pump()
        return true
    }

    private fun set(s: Link) {
        if (s == state) return
        state = s
        onLink(s)
    }

    private fun pair() {
        val dev = device ?: return
        pairing = true
        set(Link.PAIRING)
        if (dev.bondState != BluetoothDevice.BOND_BONDING && !dev.createBond()) {
            pairing = false
            set(Link.PAIR_FAILED)
        }
    }

    // The first link is direct; after a loss the system waits for GLYPH and
    // links as soon as it advertises again (autoConnect), at almost no cost.
    private fun open(autoConnect: Boolean) {
        val dev = device ?: return
        closeGatt()
        if (!wanted) return
        set(if (autoConnect) Link.WAITING else Link.CONNECTING)
        cacheRefreshed = false
        gatt = dev.connectGatt(context, autoConnect, callback, BluetoothDevice.TRANSPORT_LE)
    }

    private fun closeGatt() {
        gatt?.let { g ->
            runCatching { g.disconnect() }
            runCatching { g.close() }
        }
        gatt = null
        rx = null
        queue.clear()
        writing = false
    }

    private fun subscribe(g: BluetoothGatt) {
        val svc = g.getService(SERVICE)
        if (svc == null && !cacheRefreshed) {
            // Android keeps a paired device's list of services, and GLYPH
            // updated over Wi-Fi does not tell it the list changed: the old
            // list, without the watch's service, came back. Read it afresh once.
            cacheRefreshed = true
            if (refreshCache(g)) {
                main.postDelayed({ if (g == gatt) g.discoverServices() }, 600)
                return
            }
        }
        if (svc == null) {
            // A GLYPH whose firmware predates the watch: it has only the phone's service.
            wanted = false
            closeGatt()
            set(Link.OUTDATED)
            return
        }
        val tx = svc.getCharacteristic(TX)
        rx = svc.getCharacteristic(RX)
        val cccd = tx?.getDescriptor(CCCD)
        if (tx == null || rx == null || cccd == null) { g.disconnect(); return }
        g.setCharacteristicNotification(tx, true)
        g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
    }

    // BluetoothGatt.refresh() is not public, but every Android since 4.3 has it.
    private fun refreshCache(g: BluetoothGatt): Boolean = runCatching {
        g.javaClass.getMethod("refresh").invoke(g) as? Boolean ?: false
    }.getOrDefault(false)

    private fun online(g: BluetoothGatt) {
        everOnline = true
        g.requestConnectionPriority(BluetoothGatt.CONNECTION_PRIORITY_LOW_POWER)
        set(Link.ONLINE)
    }

    private fun pump() {
        if (writing) return
        val g = gatt ?: return
        val c = rx ?: return
        val next = queue.removeFirstOrNull() ?: return
        val rc = g.writeCharacteristic(c, next, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT)
        if (rc == BluetoothStatusCodes.SUCCESS) {
            writing = true
        } else {
            queue.addFirst(next)
            main.postDelayed({ pump() }, 150)
        }
    }

    private val callback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            main.post {
                if (g != gatt) return@post
                when (newState) {
                    BluetoothProfile.STATE_CONNECTED -> {
                        set(Link.CONNECTING)
                        // Room for a whole line in one notification.
                        if (!g.requestMtu(247)) g.discoverServices()
                    }
                    BluetoothProfile.STATE_DISCONNECTED -> {
                        if (!wanted || state == Link.OUTDATED || state == Link.FORGOTTEN) {
                            closeGatt()
                            return@post
                        }
                        // Back as soon as GLYPH is: a few seconds for a quick
                        // drop, then the patient system wait.
                        closeGatt()
                        set(Link.WAITING)
                        main.postDelayed({ if (wanted && gatt == null) open(autoConnect = true) }, 1500)
                    }
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            main.post { if (g == gatt) g.discoverServices() }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                if (g != gatt) return@post
                if (status != BluetoothGatt.GATT_SUCCESS) { g.disconnect(); return@post }
                subscribe(g)
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            main.post {
                if (g != gatt) return@post
                when {
                    status == BluetoothGatt.GATT_SUCCESS -> online(g)
                    status in AUTH_ERRORS -> {
                        val dev = device
                        if (dev != null && dev.bondState == BluetoothDevice.BOND_BONDED) {
                            // We have a pairing, GLYPH does not: it was told to forget.
                            wanted = false
                            closeGatt()
                            set(Link.FORGOTTEN)
                        } else pair()
                    }
                    else -> g.disconnect()
                }
            }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            main.post {
                if (g != gatt) return@post
                writing = false
                pump()
            }
        }

        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            val line = String(value, Charsets.UTF_8)
            main.post { if (g == gatt) onLine(line) }
        }
    }
}
