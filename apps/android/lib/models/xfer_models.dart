enum XferTab { send('Send'), receive('Receive'), vault('Vault'), settings('Settings'); const XferTab(this.label); final String label; }

class XferSettings {
  const XferSettings({
    this.deviceName = 'Android-Device', this.theme = 'system', this.cryptoMode = 1,
    this.integrityMode = 2, this.poolMib = 64, this.maxChannels = 4, this.tcpPort = 47911,
    this.enableLz4 = true, this.enableResume = true, this.enableAsyncFinalize = true, this.conflictPolicy = 0,
  });
  final String deviceName, theme;
  final int cryptoMode, integrityMode, poolMib, maxChannels, tcpPort, conflictPolicy;
  final bool enableLz4, enableResume, enableAsyncFinalize;
  factory XferSettings.fromMap(Map<Object?, Object?> m) => XferSettings(
    deviceName: (m['deviceName'] as String?) ?? 'Android-Device',
    theme: (m['theme'] as String?) ?? 'system',
    cryptoMode: ((m['cryptoMode'] as num?)?.toInt() ?? 1).clamp(0, 2),
    integrityMode: ((m['integrityMode'] as num?)?.toInt() ?? 2).clamp(0, 2),
    poolMib: ((m['poolMib'] as num?)?.toInt() ?? 64).clamp(32, 128),
    maxChannels: ((m['maxChannels'] as num?)?.toInt() ?? 4).clamp(1, 4),
    tcpPort: ((m['tcpPort'] as num?)?.toInt() ?? 47911).clamp(1024, 65535),
    enableLz4: (m['enableLz4'] as bool?) ?? true, enableResume: (m['enableResume'] as bool?) ?? true,
    enableAsyncFinalize: (m['enableAsyncFinalize'] as bool?) ?? true,
    conflictPolicy: ((m['conflictPolicy'] as num?)?.toInt() ?? 0).clamp(0, 3),
  );
  Map<String, Object> toMap() => {
    'deviceName': deviceName, 'theme': theme, 'cryptoMode': cryptoMode, 'integrityMode': integrityMode,
    'poolMib': poolMib, 'maxChannels': maxChannels, 'tcpPort': tcpPort, 'enableLz4': enableLz4,
    'enableResume': enableResume, 'enableAsyncFinalize': enableAsyncFinalize, 'conflictPolicy': conflictPolicy,
  };
  XferSettings copyWith({String? deviceName, String? theme, int? cryptoMode, int? integrityMode, int? poolMib, int? maxChannels, int? tcpPort, bool? enableLz4, bool? enableResume, bool? enableAsyncFinalize, int? conflictPolicy}) => XferSettings(
    deviceName: deviceName ?? this.deviceName, theme: theme ?? this.theme, cryptoMode: cryptoMode ?? this.cryptoMode,
    integrityMode: integrityMode ?? this.integrityMode, poolMib: poolMib ?? this.poolMib, maxChannels: maxChannels ?? this.maxChannels,
    tcpPort: tcpPort ?? this.tcpPort, enableLz4: enableLz4 ?? this.enableLz4, enableResume: enableResume ?? this.enableResume,
    enableAsyncFinalize: enableAsyncFinalize ?? this.enableAsyncFinalize, conflictPolicy: conflictPolicy ?? this.conflictPolicy,
  );
}

class SourceItem {
  const SourceItem({required this.relPath, required this.size, required this.isDir});
  final String relPath; final int size; final bool isDir;
  factory SourceItem.fromMap(Map<Object?, Object?> m) => SourceItem(relPath: (m['relPath'] as String?) ?? 'item', size: (m['size'] as num?)?.toInt() ?? 0, isDir: (m['isDir'] as bool?) ?? false);
}

class PeerInfo {
  const PeerInfo({required this.instanceId, required this.ip, required this.port, required this.osKind, required this.flags, required this.name});
  final int instanceId, port, osKind, flags; final String ip, name;
  String get osLabel { switch (osKind) { case 1: return 'Linux'; case 2: return 'Windows'; case 3: return 'macOS'; case 5: return 'Android'; default: return 'Device'; } }
  factory PeerInfo.fromMap(Map<Object?, Object?> m) => PeerInfo(
    instanceId: (m['instanceId'] as num?)?.toInt() ?? 0, ip: (m['ip'] as String?) ?? '',
    port: (m['port'] as num?)?.toInt() ?? 47911, osKind: (m['osKind'] as num?)?.toInt() ?? 0,
    flags: (m['flags'] as num?)?.toInt() ?? 0, name: (m['name'] as String?) ?? 'XFER Device',
  );
}

class TransferState {
  const TransferState({
    this.isActive = false, this.isReceiving = false, this.stateCode = 0, this.lastError = 0,
    this.errorHint = '', this.errorDetails = '', this.totalBytes = 0, this.diskBytesDone = 0, this.totalFiles = 0,
    this.filesDone = 0, this.filesSkipped = 0, this.netBps = 0, this.etaSeconds = 0,
    this.listeningIp, this.listeningPort = 0, this.pairingUri, this.isExporting = false,
    this.isPaused = false, this.activeChannels = 0, this.isEncrypted = false, this.isAtRest = false,
  });
  final bool isActive, isReceiving, isExporting, isPaused, isEncrypted, isAtRest;
  final int stateCode, lastError, totalBytes, diskBytesDone, totalFiles, filesDone, filesSkipped, netBps, etaSeconds, listeningPort, activeChannels;
  final String errorHint, errorDetails; final String? listeningIp, pairingUri;
  bool get shouldShowDialog => isActive && ((stateCode >= 3 && stateCode <= 6) || isExporting || !isReceiving);
  factory TransferState.fromMap(Map<Object?, Object?> m) => TransferState(
    isActive: (m['isActive'] as bool?) ?? false, isReceiving: (m['isReceiving'] as bool?) ?? false,
    stateCode: (m['stateCode'] as num?)?.toInt() ?? 0, lastError: (m['lastError'] as num?)?.toInt() ?? 0,
    errorHint: (m['errorHint'] as String?) ?? '', errorDetails: (m['errorDetails'] as String?) ?? '', totalBytes: (m['totalBytes'] as num?)?.toInt() ?? 0,
    diskBytesDone: (m['diskBytesDone'] as num?)?.toInt() ?? 0, totalFiles: (m['totalFiles'] as num?)?.toInt() ?? 0,
    filesDone: (m['filesDone'] as num?)?.toInt() ?? 0, filesSkipped: (m['filesSkipped'] as num?)?.toInt() ?? 0,
    netBps: (m['netBps'] as num?)?.toInt() ?? 0, etaSeconds: (m['etaSeconds'] as num?)?.toInt() ?? 0,
    listeningIp: m['listeningIp'] as String?, listeningPort: (m['listeningPort'] as num?)?.toInt() ?? 0,
    pairingUri: m['pairingUri'] as String?, isExporting: (m['isExporting'] as bool?) ?? false,
    isPaused: (m['isPaused'] as bool?) ?? false, activeChannels: (m['activeChannels'] as num?)?.toInt() ?? 0,
    isEncrypted: (m['isEncrypted'] as bool?) ?? false, isAtRest: (m['isAtRest'] as bool?) ?? false,
  );
}

class VaultState { const VaultState({this.running = false, this.filesDone = 0, this.message = '', this.error = false}); final bool running, error; final int filesDone; final String message; }
class SasPrompt { const SasPrompt({required this.sasCode, this.fingerprint}); final String sasCode; final String? fingerprint; String get formatted => sasCode.length == 6 ? '${sasCode.substring(0, 3)} ${sasCode.substring(3)}' : sasCode; }
class ConflictPrompt { const ConflictPrompt({required this.fileId, required this.relPath}); final int fileId; final String relPath; }

String stateName(int code) {
  switch (code) {
    case 0: return 'Idle'; case 1: return 'Handshake'; case 2: return 'Authenticating'; case 3: return 'Syncing Manifest';
    case 4: return 'Transferring'; case 5: return 'Paused'; case 6: return 'Finalizing'; case 7: return 'Completed';
    case 8: return 'Cancelled'; case 9: return 'Failed'; default: return 'Unknown';
  }
}
String formatBytes(int bytes) {
  final b = bytes < 0 ? 0.0 : bytes.toDouble();
  if (b >= 1073741824.0) return '${(b / 1073741824.0).toStringAsFixed(2)} GiB';
  if (b >= 1048576.0) return '${(b / 1048576.0).toStringAsFixed(2)} MiB';
  if (b >= 1024.0) return '${(b / 1024.0).toStringAsFixed(1)} KiB';
  return '${bytes < 0 ? 0 : bytes} B';
}
String formatEta(int sec) {
  if (sec <= 0) return '--';
  final h = sec ~/ 3600, m = (sec % 3600) ~/ 60, s = sec % 60;
  if (h > 0) return '${h}h ${m}m'; if (m > 0) return '${m}m ${s}s'; return '${s}s';
}
