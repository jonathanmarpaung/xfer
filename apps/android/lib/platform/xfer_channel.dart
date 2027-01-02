import 'dart:async';
import 'package:flutter/services.dart';

class XferChannel {
  static const MethodChannel _control = MethodChannel('dev.xfer.android/control');
  static const EventChannel _events = EventChannel('dev.xfer.android/events');
  Stream<Map<Object?, Object?>> get events => _events.receiveBroadcastStream().map((e) => e as Map<Object?, Object?>);
  Future<Map<Object?, Object?>> getInitialState() async => (await _control.invokeMethod<Map<Object?, Object?>>('getInitialState')) ?? const {};
  Future<Map<Object?, Object?>> updateSettings(Map<String, Object> map) async => (await _control.invokeMethod<Map<Object?, Object?>>('updateSettings', map)) ?? map;
  Future<bool> checkNetwork() async => (await _control.invokeMethod<bool>('checkNetwork')) ?? false;
  Future<List<Object?>> pickFiles() async => (await _control.invokeMethod<List<Object?>>('pickFiles')) ?? const [];
  Future<List<Object?>> pickFolder() async => (await _control.invokeMethod<List<Object?>>('pickFolder')) ?? const [];
  Future<void> removeQueueItem(int index) async => _control.invokeMethod<bool>('removeQueueItem', {'index': index});
  Future<void> clearQueue() async => _control.invokeMethod<bool>('clearQueue');
  Future<void> setDiscoveryActive(bool active) async => _control.invokeMethod<bool>('setDiscoveryActive', {'active': active});
  Future<void> probeDiscovery() async => _control.invokeMethod<bool>('probeDiscovery');
  Future<String?> scanQr() async => _control.invokeMethod<String>('scanQr');
  Future<Uint8List?> generateQrPng(String uri, {int sizePx = 512}) async => _control.invokeMethod<Uint8List>('generateQrPng', {'uri': uri, 'sizePx': sizePx});
  Future<String?> startSend(String target, {String? passphrase}) async => _control.invokeMethod<String>('startSend', {'target': target, 'passphrase': passphrase});
  Future<String?> startReceive() async => _control.invokeMethod<String>('startReceive');
  Future<void> confirmAuth({required bool accepted, bool remember = false, String? fingerprint}) async => _control.invokeMethod<bool>('confirmAuth', {'accepted': accepted, 'remember': remember, 'fingerprint': fingerprint});
  Future<void> resolveConflict(int fileId, int decision) async => _control.invokeMethod<bool>('resolveConflict', {'fileId': fileId, 'decision': decision});
  Future<void> togglePause() async => _control.invokeMethod<bool>('togglePause');
  Future<void> cancelSession({bool keepPartial = true}) async => _control.invokeMethod<bool>('cancelSession', {'keepPartial': keepPartial});
  Future<String?> runVault({required bool isEncrypt, required String passphrase}) async => _control.invokeMethod<String>('runVault', {'isEncrypt': isEncrypt, 'passphrase': passphrase});
  Future<void> setFlagSecure(bool enabled) async => _control.invokeMethod<bool>('setFlagSecure', {'enabled': enabled});
}
