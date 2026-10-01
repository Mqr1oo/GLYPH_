// GLYPH for Android.
//
// The app is the same GLYPH web app the site serves, shown full screen, with
// the parts a phone app needs done natively: Bluetooth (react-native-ble-plx,
// handed to the page as navigator.bluetooth by src/bridge.ts), notifications
// that arrive with the app in the background, saving files, keeping the
// screen on while a route is followed. The page caches itself for offline use
// on the first launch, so after that it opens without internet.

import { StatusBar } from 'expo-status-bar';
import { useCallback, useEffect, useRef, useState } from 'react';
import {
  ActivityIndicator, AppState, BackHandler, FlatList, Linking, Modal,
  PermissionsAndroid, Platform, Pressable, StyleSheet, Text, View,
} from 'react-native';
import { SafeAreaProvider, SafeAreaView } from 'react-native-safe-area-context';
import { WebView, type WebViewMessageEvent } from 'react-native-webview';
import { BleManager, State, type Device, type Subscription } from 'react-native-ble-plx';
import * as Notifications from 'expo-notifications';
import * as Clipboard from 'expo-clipboard';
import * as Sharing from 'expo-sharing';
import { File, Paths } from 'expo-file-system';
import { activateKeepAwakeAsync, deactivateKeepAwake } from 'expo-keep-awake';
import { BRIDGE_JS } from './src/bridge';

const APP_URL = 'https://mqr1oo.github.io/GLYPH_/dashboard/glyph.html?app=android';
const APP_ORIGIN = 'https://mqr1oo.github.io';
const SCAN_SECONDS = 20;
const MTU = 247;   // the firmware sizes its upload chunks for one write at this MTU

const ble = new BleManager();

Notifications.setNotificationHandler({
  handleNotification: async () => ({
    shouldPlaySound: true,
    shouldSetBadge: false,
    shouldShowBanner: true,
    shouldShowList: true,
  }),
});

type Found = { id: string; name: string; rssi: number | null };
type Picker = { prefixes: string[]; resolve: (d: Found) => void; reject: (e: Error) => void };

function namedError(name: string, message: string) {
  const e = new Error(message);
  e.name = name;
  return e;
}

async function setUpChannels() {
  if (Platform.OS !== 'android') return;
  await Notifications.setNotificationChannelAsync('messages', {
    name: 'Messages', importance: Notifications.AndroidImportance.HIGH,
    vibrationPattern: [0, 120, 60, 120],
  });
  await Notifications.setNotificationChannelAsync('alerts', {
    name: 'SOS and alerts', importance: Notifications.AndroidImportance.MAX,
    vibrationPattern: [0, 300, 120, 300, 120, 300], bypassDnd: true,
  });
  await Notifications.setNotificationChannelAsync('transfers', {
    name: 'Transfers', importance: Notifications.AndroidImportance.DEFAULT,
  });
}

async function bluetoothPermissions(): Promise<boolean> {
  if (Platform.OS !== 'android') return true;
  if (Platform.Version >= 31) {
    const r = await PermissionsAndroid.requestMultiple([
      PermissionsAndroid.PERMISSIONS.BLUETOOTH_SCAN,
      PermissionsAndroid.PERMISSIONS.BLUETOOTH_CONNECT,
    ]);
    return Object.values(r).every(v => v === PermissionsAndroid.RESULTS.GRANTED);
  }
  const r = await PermissionsAndroid.request(PermissionsAndroid.PERMISSIONS.ACCESS_FINE_LOCATION);
  return r === PermissionsAndroid.RESULTS.GRANTED;
}

export default function App() {
  const web = useRef<WebView>(null);
  const [picker, setPicker] = useState<Picker | null>(null);
  const [found, setFound] = useState<Found[]>([]);
  const [scanning, setScanning] = useState(false);
  const [failed, setFailed] = useState(false);
  const [loading, setLoading] = useState(true);
  const monitors = useRef(new Map<string, Subscription>());
  const disconnectSubs = useRef(new Map<string, Subscription>());
  const appState = useRef(AppState.currentState);

  // ---------------------------------------------------------------- page I/O
  const toPage = useCallback((js: string) => {
    web.current?.injectJavaScript(js + ';true;');
  }, []);

  const reply = useCallback((id: number, ok: boolean, value?: unknown) => {
    toPage(`window.__glyphReply(${id}, ${ok}, ${JSON.stringify(value ?? null)})`);
  }, [toPage]);

  const event = useCallback((ev: object) => {
    toPage(`window.__glyphEvent && window.__glyphEvent(${JSON.stringify(ev)})`);
  }, [toPage]);

  // ---------------------------------------------------------------- notifications
  const notify = useCallback(async (title: string, body: string, type: string, tag?: string, tab?: string | null) => {
    const channelId = type === 'alert' ? 'alerts' : type === 'done' ? 'transfers' : 'messages';
    try {
      await Notifications.scheduleNotificationAsync({
        identifier: tag || undefined,
        content: { title, body, data: { tab: tab || null }, sound: true },
        trigger: Platform.OS === 'android' ? { channelId } : null,
      });
    } catch { /* notifications off: nothing to do */ }
  }, []);

  // A message from the radio while the app is in the background. The page
  // may be paused then, so the native side posts it; the tag is the one the
  // page uses, so the two never show the same message twice.
  const notifyFromLine = useCallback((b64: string) => {
    if (appState.current === 'active') return;
    let line = '';
    try { line = atob(b64).trim(); } catch { return; }
    if (!line || line.startsWith('SYS_') || line.startsWith('[TX') || line.startsWith('[SYS]')) return;
    if (/\bSOS\b/.test(line)) { notify('SOS received', line, 'alert', 'glyph-sos', 'tab-comms'); return; }
    const m = line.match(/^\[[^\]]*\]\s*([^:]{1,24}):\s*(.*)$/);
    notify(m ? m[1] : 'GLYPH', m ? m[2] : line, 'msg', 'glyph-msg', 'tab-comms');
  }, [notify]);

  useEffect(() => {
    setUpChannels();
    const sub = AppState.addEventListener('change', s => { appState.current = s; });
    const tap = Notifications.addNotificationResponseReceivedListener(r => {
      const tab = r.notification.request.content.data?.tab;
      if (typeof tab === 'string') event({ type: 'open-tab', tab });
    });
    return () => { sub.remove(); tap.remove(); };
  }, [event]);

  // ---------------------------------------------------------------- device chooser
  const stopScan = useCallback(() => {
    ble.stopDeviceScan().catch(() => {});
    setScanning(false);
  }, []);

  const startScan = useCallback((prefixes: string[]) => {
    setFound([]);
    setScanning(true);
    const seen = new Map<string, Found>();
    ble.startDeviceScan(null, { allowDuplicates: false }, (error, d) => {
      if (error) { setScanning(false); return; }
      if (!d) return;
      const name = d.name || d.localName || '';
      if (!name) return;
      if (prefixes.length && !prefixes.some(p => name.startsWith(p))) return;
      seen.set(d.id, { id: d.id, name, rssi: d.rssi });
      setFound(Array.from(seen.values()).sort((a, b) => (b.rssi ?? -999) - (a.rssi ?? -999)));
    });
    setTimeout(() => setScanning(s => { if (s) ble.stopDeviceScan().catch(() => {}); return false; }), SCAN_SECONDS * 1000);
  }, []);

  const choose = useCallback((d: Found) => {
    stopScan();
    picker?.resolve(d);
    setPicker(null);
  }, [picker, stopScan]);

  const cancelPicker = useCallback(() => {
    stopScan();
    picker?.reject(namedError('NotFoundError', 'User cancelled the requestDevice() chooser.'));
    setPicker(null);
  }, [picker, stopScan]);

  // ---------------------------------------------------------------- Bluetooth calls
  const handleCall = useCallback(async (id: number, op: string, a: any) => {
    try {
      switch (op) {
        case 'available':
          return reply(id, true, (await ble.state()) !== State.Unsupported);

        case 'request': {
          if (!(await bluetoothPermissions())) {
            throw namedError('NotAllowedError', 'Bluetooth permission was not given. Allow "Nearby devices" for GLYPH in Android settings.');
          }
          if ((await ble.state()) === State.PoweredOff) {
            throw namedError('NotAllowedError', 'Bluetooth is off. Turn it on and try again.');
          }
          const prefixes: string[] = (a.filters || []).map((f: any) => f.namePrefix || f.name).filter(Boolean);
          const d = await new Promise<Found>((resolve, reject) => {
            setPicker({ prefixes, resolve, reject });
            startScan(prefixes);
          });
          return reply(id, true, { id: d.id, name: d.name });
        }

        case 'connect': {
          const dev: Device = await ble.connectToDevice(a.dev, { requestMTU: MTU, timeout: 15000 });
          await dev.discoverAllServicesAndCharacteristics();
          disconnectSubs.current.get(a.dev)?.remove();
          disconnectSubs.current.set(a.dev, ble.onDeviceDisconnected(a.dev, () => {
            monitors.current.forEach((s, k) => { if (k.startsWith(a.dev + '|')) { s.remove(); monitors.current.delete(k); } });
            event({ type: 'disconnected', dev: a.dev });
          }));
          return reply(id, true);
        }

        case 'disconnect':
          await ble.cancelDeviceConnection(a.dev).catch(() => {});
          return reply(id, true);

        case 'service': {
          const svcs = await ble.servicesForDevice(a.dev);
          if (!svcs.some(s => s.uuid.toLowerCase() === a.svc)) throw namedError('NotFoundError', 'Service not found on the device.');
          return reply(id, true);
        }

        case 'characteristic': {
          const chs = await ble.characteristicsForDevice(a.dev, a.svc);
          if (!chs.some(c => c.uuid.toLowerCase() === a.ch)) throw namedError('NotFoundError', 'Characteristic not found on the device.');
          return reply(id, true);
        }

        case 'notify': {
          const key = `${a.dev}|${a.svc}|${a.ch}`;
          monitors.current.get(key)?.remove();
          monitors.current.set(key, ble.monitorCharacteristicForDevice(a.dev, a.svc, a.ch, (err, c) => {
            if (err || !c?.value) return;
            event({ type: 'value', key, b64: c.value });
            notifyFromLine(c.value);
          }));
          return reply(id, true);
        }

        case 'unnotify': {
          const key = `${a.dev}|${a.svc}|${a.ch}`;
          monitors.current.get(key)?.remove();
          monitors.current.delete(key);
          return reply(id, true);
        }

        case 'write':
          if (a.response) await ble.writeCharacteristicWithResponseForDevice(a.dev, a.svc, a.ch, a.b64);
          else await ble.writeCharacteristicWithoutResponseForDevice(a.dev, a.svc, a.ch, a.b64);
          return reply(id, true);

        case 'read': {
          const c = await ble.readCharacteristicForDevice(a.dev, a.svc, a.ch);
          return reply(id, true, c.value || '');
        }

        case 'requestNotify': {
          await setUpChannels();
          const cur = await Notifications.getPermissionsAsync();
          const res = cur.granted ? cur : await Notifications.requestPermissionsAsync();
          return reply(id, true, !!res.granted);
        }

        case 'saveFile': {
          const safe = String(a.name || 'glyph.txt').replace(/[^A-Za-z0-9._-]/g, '_');
          const f = new File(Paths.cache, safe);
          if (f.exists) f.delete();
          f.create();
          f.write(String(a.text ?? ''));
          if (await Sharing.isAvailableAsync()) {
            await Sharing.shareAsync(f.uri, { mimeType: a.mime || 'text/plain', dialogTitle: safe });
          }
          return reply(id, true);
        }

        case 'copy':
          await Clipboard.setStringAsync(String(a.text ?? ''));
          return reply(id, true);

        default:
          throw namedError('NotSupportedError', 'Unknown call ' + op);
      }
    } catch (e: any) {
      reply(id, false, { name: e?.name || 'NetworkError', message: e?.message || String(e) });
    }
  }, [reply, event, startScan, notifyFromLine]);

  const onMessage = useCallback((e: WebViewMessageEvent) => {
    // Only the GLYPH page may drive Bluetooth.
    if (!e.nativeEvent.url.startsWith(APP_ORIGIN)) return;
    let msg: any;
    try { msg = JSON.parse(e.nativeEvent.data); } catch { return; }
    if (msg.kind === 'call') handleCall(msg.id, msg.op, msg.args || {});
    else if (msg.kind === 'notify') notify(msg.title, msg.body, msg.type, msg.tag, msg.tab);
    else if (msg.kind === 'keepAwake') {
      if (msg.on) activateKeepAwakeAsync('glyph').catch(() => {});
      else deactivateKeepAwake('glyph').catch(() => {});
    }
  }, [handleCall, notify]);

  // Back goes back inside the page first (a dialog, a sheet), then leaves.
  useEffect(() => {
    const sub = BackHandler.addEventListener('hardwareBackPress', () => {
      if (picker) { cancelPicker(); return true; }
      return false;
    });
    return () => sub.remove();
  }, [picker, cancelPicker]);

  // ---------------------------------------------------------------- view
  return (
    <SafeAreaProvider>
      <SafeAreaView style={styles.root} edges={['top', 'bottom']}>
        <StatusBar style="light" />
        {failed ? (
          <View style={styles.center}>
            <Text style={styles.title}>Connect to the internet once</Text>
            <Text style={styles.body}>
              GLYPH saves itself on your phone the first time it opens. After that it works without internet.
            </Text>
            <Pressable style={styles.button} onPress={() => { setFailed(false); setLoading(true); web.current?.reload(); }}>
              <Text style={styles.buttonText}>Try again</Text>
            </Pressable>
          </View>
        ) : null}
        <WebView
          ref={web}
          style={[styles.web, failed && styles.hidden]}
          source={{ uri: APP_URL }}
          injectedJavaScriptBeforeContentLoaded={BRIDGE_JS}
          onMessage={onMessage}
          javaScriptEnabled
          domStorageEnabled
          cacheEnabled
          allowFileAccess={false}
          setSupportMultipleWindows={false}
          mediaPlaybackRequiresUserAction
          overScrollMode="never"
          bounces={false}
          pullToRefreshEnabled={false}
          textZoom={100}
          originWhitelist={['https://*']}
          onShouldStartLoadWithRequest={req => {
            // GLYPH pages stay inside; anything else (GitHub, the privacy
            // page's links) opens in the browser.
            if (req.url.startsWith(APP_ORIGIN) || req.url.startsWith('about:') || req.url.startsWith('blob:')) return true;
            Linking.openURL(req.url).catch(() => {});
            return false;
          }}
          onLoadEnd={() => setLoading(false)}
          onError={() => { setLoading(false); setFailed(true); }}
          onHttpError={e => { if (e.nativeEvent.statusCode >= 500) setFailed(true); }}
        />
        {loading && !failed ? (
          <View style={styles.loading} pointerEvents="none">
            <ActivityIndicator color="#0A84FF" />
          </View>
        ) : null}

        <Modal visible={!!picker} transparent animationType="slide" onRequestClose={cancelPicker}>
          <View style={styles.sheetBg}>
            <View style={styles.sheet}>
              <View style={styles.grip} />
              <Text style={styles.sheetTitle}>Choose your GLYPH</Text>
              <Text style={styles.sheetSub}>
                {scanning ? 'Looking for devices nearby…' : found.length ? 'Tap one to connect.' : 'Nothing found. Is GLYPH on and close by?'}
              </Text>
              <FlatList
                style={styles.list}
                data={found}
                keyExtractor={d => d.id}
                renderItem={({ item }) => (
                  <Pressable style={({ pressed }) => [styles.row, pressed && styles.rowPressed]} onPress={() => choose(item)}>
                    <Text style={styles.rowName}>{item.name}</Text>
                    <Text style={styles.rowSub}>{item.rssi != null ? `${item.rssi} dBm` : ''}</Text>
                  </Pressable>
                )}
              />
              <View style={styles.sheetActions}>
                {!scanning ? (
                  <Pressable style={styles.secondary} onPress={() => picker && startScan(picker.prefixes)}>
                    <Text style={styles.secondaryText}>Search again</Text>
                  </Pressable>
                ) : <ActivityIndicator color="#0A84FF" style={{ marginRight: 12 }} />}
                <Pressable style={styles.secondary} onPress={cancelPicker}>
                  <Text style={styles.secondaryText}>Cancel</Text>
                </Pressable>
              </View>
            </View>
          </View>
        </Modal>
      </SafeAreaView>
    </SafeAreaProvider>
  );
}

const styles = StyleSheet.create({
  root: { flex: 1, backgroundColor: '#000' },
  web: { flex: 1, backgroundColor: '#000' },
  hidden: { height: 0, flex: 0 },
  loading: { ...StyleSheet.absoluteFill, alignItems: 'center', justifyContent: 'center' },
  center: { flex: 1, alignItems: 'center', justifyContent: 'center', padding: 32 },
  title: { color: '#fff', fontSize: 22, fontWeight: '700', textAlign: 'center', marginBottom: 10 },
  body: { color: 'rgba(235,235,245,0.62)', fontSize: 16, textAlign: 'center', lineHeight: 22, marginBottom: 24 },
  button: { backgroundColor: '#0A84FF', borderRadius: 999, paddingHorizontal: 28, paddingVertical: 13 },
  buttonText: { color: '#fff', fontSize: 17, fontWeight: '600' },
  sheetBg: { flex: 1, justifyContent: 'flex-end', backgroundColor: 'rgba(0,0,0,0.5)' },
  sheet: { backgroundColor: '#1C1C1E', borderTopLeftRadius: 28, borderTopRightRadius: 28, padding: 18, paddingBottom: 28, maxHeight: '70%' },
  grip: { alignSelf: 'center', width: 36, height: 5, borderRadius: 3, backgroundColor: '#3A3A3C', marginBottom: 14 },
  sheetTitle: { color: '#fff', fontSize: 22, fontWeight: '700' },
  sheetSub: { color: 'rgba(235,235,245,0.62)', fontSize: 15, marginTop: 4, marginBottom: 12 },
  list: { flexGrow: 0, borderRadius: 14, backgroundColor: '#2C2C2E' },
  row: { paddingHorizontal: 16, paddingVertical: 14, flexDirection: 'row', justifyContent: 'space-between', borderBottomWidth: StyleSheet.hairlineWidth, borderBottomColor: 'rgba(84,84,88,0.55)' },
  rowPressed: { backgroundColor: '#3A3A3C' },
  rowName: { color: '#fff', fontSize: 17 },
  rowSub: { color: 'rgba(235,235,245,0.62)', fontSize: 15 },
  sheetActions: { flexDirection: 'row', justifyContent: 'flex-end', alignItems: 'center', marginTop: 16, gap: 10 },
  secondary: { backgroundColor: 'rgba(118,118,128,0.24)', borderRadius: 999, paddingHorizontal: 18, paddingVertical: 10 },
  secondaryText: { color: '#0A84FF', fontSize: 16, fontWeight: '600' },
});
