import 'dart:async';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import '../models/xfer_models.dart';
import '../platform/xfer_channel.dart';

class ToastMessage { const ToastMessage(this.text, {this.isError = false, this.details}); final String text; final bool isError; final String? details; }

class XferController extends ChangeNotifier {
  XferController({XferChannel? channel}) : _ch = channel ?? XferChannel();
  static const int maxSpeedSamples = 60;
  final XferChannel _ch;
  StreamSubscription<Map<Object?, Object?>>? _sub;

  XferTab _tab = XferTab.send; String _version = '2.0.0'; XferSettings _settings = const XferSettings();
  bool _isOnLocalNetwork = true; int _availableBytes = 0;
  List<SourceItem> _queue = const []; List<PeerInfo> _peers = const [];
  TransferState _transfer = const TransferState(); VaultState _vault = const VaultState();
  final List<int> _speedSamples = []; Uint8List? _qrPng; String? _lastQrUri; String _target = '';
  SasPrompt? _pendingSas; ConflictPrompt? _pendingConflict; ToastMessage? _pendingToast;

  XferTab get tab => _tab; String get version => _version; XferSettings get settings => _settings;
  bool get isOnLocalNetwork => _isOnLocalNetwork; int get availableBytes => _availableBytes;
  List<SourceItem> get queue => List.unmodifiable(_queue);
  int get totalQueueBytes => _queue.fold(0, (a, b) => a + b.size);
  List<PeerInfo> get peers => List.unmodifiable(_peers);
  TransferState get transfer => _transfer; VaultState get vault => _vault;
  List<int> get speedSamples => List.unmodifiable(_speedSamples);
  Uint8List? get qrPng => _qrPng; String get target => _target;

  SasPrompt? consumeSas() { final p = _pendingSas; _pendingSas = null; return p; }
  ConflictPrompt? consumeConflict() { final p = _pendingConflict; _pendingConflict = null; return p; }
  ToastMessage? consumeToast() { final t = _pendingToast; _pendingToast = null; return t; }
  bool get hasPendingSas => _pendingSas != null;
  bool get hasPendingConflict => _pendingConflict != null;
  bool get hasPendingToast => _pendingToast != null;

  Future<void> init() async {
    _sub = _ch.events.listen(_onNativeEvent);
    final init = await _ch.getInitialState();
    _version = (init['version'] as String?) ?? '2.0.0';
    final sm = init['settings'] as Map<Object?, Object?>?; if (sm != null) _settings = XferSettings.fromMap(sm);
    _isOnLocalNetwork = (init['isOnLocalNetwork'] as bool?) ?? true;
    _availableBytes = (init['availableBytes'] as num?)?.toInt() ?? 0;
    final tm = init['transfer'] as Map<Object?, Object?>?; if (tm != null) _transfer = TransferState.fromMap(tm);
    _queue = (init['queue'] as List<Object?>? ?? const []).whereType<Map<Object?, Object?>>().map(SourceItem.fromMap).toList();
    if (init['hadShared'] == true) { _tab = XferTab.send; _emitToast('Added ${_queue.length} shared item(s).'); }
    await _syncFlagSecure(); await _ch.setDiscoveryActive(_tab == XferTab.send); await _maybeRefreshQr();
    notifyListeners();
  }
  @override void dispose() { _sub?.cancel(); super.dispose(); }
  void _emitToast(String text, {bool isError = false, String? details}) { _pendingToast = ToastMessage(text, isError: isError, details: details); notifyListeners(); }

  Future<void> setTab(XferTab next) async {
    if (_tab == next) return; _tab = next;
    await _ch.setDiscoveryActive(next == XferTab.send);
    if (next == XferTab.send || next == XferTab.receive) _isOnLocalNetwork = await _ch.checkNetwork();
    await _syncFlagSecure(); notifyListeners();
  }
  void setTarget(String v) { _target = v; notifyListeners(); }
  Future<void> _syncFlagSecure({bool sasOpen = false}) async => _ch.setFlagSecure(sasOpen || _tab == XferTab.vault || _pendingSas != null);

  void _onNativeEvent(Map<Object?, Object?> ev) {
    switch (ev['event'] as String?) {
      case 'transfer_state':
        final prev = _transfer.isActive; _transfer = TransferState.fromMap(ev);
        if (_transfer.isActive && _transfer.stateCode == 4) {
          _speedSamples.add(_transfer.netBps); if (_speedSamples.length > maxSpeedSamples) _speedSamples.removeAt(0);
        } else if (!_transfer.isActive) {
          _speedSamples.clear();
          if (prev) {
            if (_transfer.stateCode == 7) {
              _emitToast('Transfer complete (${formatBytes(_transfer.diskBytesDone)}, ${_transfer.filesDone} files).');
            } else if (_transfer.stateCode == 8) {
              _emitToast('Transfer cancelled.');
            } else if (_transfer.stateCode == 9) {
              _emitToast('Transfer failed: ${_transfer.errorHint}', isError: true, details: _transfer.errorDetails.isNotEmpty ? _transfer.errorDetails : null);
            }
          }
        }
        _maybeRefreshQr(); notifyListeners(); break;
      case 'sas_ready':
        final code = (ev['sasCode'] as String?) ?? '';
        if (code.isNotEmpty) { _pendingSas = SasPrompt(sasCode: code, fingerprint: ev['fingerprint'] as String?); _syncFlagSecure(sasOpen: true); notifyListeners(); }
        break;
      case 'conflict_prompt':
        _pendingConflict = ConflictPrompt(fileId: (ev['fileId'] as num?)?.toInt() ?? 0, relPath: (ev['relPath'] as String?) ?? 'File');
        notifyListeners(); break;
      case 'peers':
        _peers = (ev['items'] as List<Object?>? ?? const []).whereType<Map<Object?, Object?>>().map(PeerInfo.fromMap).toList();
        notifyListeners(); break;
      case 'vault_state':
        _vault = VaultState(running: (ev['running'] as bool?) ?? false, filesDone: (ev['filesDone'] as num?)?.toInt() ?? 0, message: (ev['message'] as String?) ?? '', error: (ev['error'] as bool?) ?? false);
        notifyListeners(); break;
      case 'shared_items':
        _queue = (ev['items'] as List<Object?>? ?? const []).whereType<Map<Object?, Object?>>().map(SourceItem.fromMap).toList();
        _tab = XferTab.send; _emitToast('Shared files added to queue.'); notifyListeners(); break;
      case 'toast':
        _emitToast((ev['message'] as String?) ?? '', isError: (ev['error'] as bool?) ?? false); break;
    }
  }

  Future<void> _maybeRefreshQr() async {
    final uri = _transfer.pairingUri;
    if (uri == null || uri.isEmpty) { if (_qrPng != null || _lastQrUri != null) { _qrPng = null; _lastQrUri = null; notifyListeners(); } return; }
    if (uri == _lastQrUri) return; _lastQrUri = uri; _qrPng = await _ch.generateQrPng(uri, sizePx: 512); notifyListeners();
  }
  Future<void> pickFiles() async { try { _queue = (await _ch.pickFiles()).whereType<Map<Object?, Object?>>().map(SourceItem.fromMap).toList(); notifyListeners(); } on PlatformException catch (e) { _emitToast(e.message ?? 'Could not open file picker.', isError: true); } }
  Future<void> pickFolder() async { try { _queue = (await _ch.pickFolder()).whereType<Map<Object?, Object?>>().map(SourceItem.fromMap).toList(); notifyListeners(); } on PlatformException catch (e) { _emitToast(e.message ?? 'Could not open folder picker.', isError: true); } }
  Future<void> removeQueueItem(int i) async { if (i < 0 || i >= _queue.length) return; await _ch.removeQueueItem(i); _queue = List<SourceItem>.from(_queue)..removeAt(i); notifyListeners(); }
  Future<void> clearQueue() async { await _ch.clearQueue(); _queue = const []; notifyListeners(); }
  Future<void> refreshPeers() async { _isOnLocalNetwork = await _ch.checkNetwork(); await _ch.probeDiscovery(); notifyListeners(); }
  Future<void> scanQr() async {
    try { final u = await _ch.scanQr(); if (u != null && u.isNotEmpty) { _target = u; _emitToast('Pairing QR scanned.'); notifyListeners(); } }
    on PlatformException catch (e) { _emitToast(e.code == 'CAMERA_DENIED' ? 'Camera permission denied. Paste the pairing URI manually.' : (e.message ?? 'Could not open QR scanner.'), isError: true); }
  }
  Future<void> startSend({String? passphrase}) async { final e = await _ch.startSend(_target.trim(), passphrase: passphrase); if (e != null && e.isNotEmpty) _emitToast(e, isError: true); }
  Future<void> toggleReceive() async {
    if (_transfer.isActive && _transfer.isReceiving) { await _ch.cancelSession(keepPartial: false); return; }
    _isOnLocalNetwork = await _ch.checkNetwork(); final e = await _ch.startReceive(); if (e != null && e.isNotEmpty) _emitToast(e, isError: true);
  }
  Future<void> confirmAuth({required bool accepted, bool remember = false, String? fingerprint}) async { await _ch.confirmAuth(accepted: accepted, remember: remember, fingerprint: fingerprint); await _syncFlagSecure(sasOpen: false); }
  Future<void> resolveConflict(int fid, int dec) => _ch.resolveConflict(fid, dec);
  Future<void> togglePause() => _ch.togglePause();
  Future<void> cancelSession({bool keepPartial = true}) => _ch.cancelSession(keepPartial: keepPartial);
  Future<void> runVault({required bool isEncrypt, required String passphrase}) async {
    try { final e = await _ch.runVault(isEncrypt: isEncrypt, passphrase: passphrase); if (e != null && e.isNotEmpty) _emitToast(e, isError: true); }
    on PlatformException catch (e) { _emitToast(e.message ?? 'Could not open file picker.', isError: true); }
  }
  Future<void> updateSettings(XferSettings next) async { _settings = XferSettings.fromMap(await _ch.updateSettings(next.toMap())); notifyListeners(); }
}
