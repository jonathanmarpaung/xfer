import 'package:flutter/material.dart';
import '../models/xfer_models.dart';
import '../state/xfer_controller.dart';

class SettingsScreen extends StatefulWidget { const SettingsScreen({super.key, required this.controller}); final XferController controller; @override State<SettingsScreen> createState() => _SettingsScreenState(); }
class _SettingsScreenState extends State<SettingsScreen> {
  final TextEditingController _nameCtrl = TextEditingController(), _portCtrl = TextEditingController();
  @override void initState() { super.initState(); _sync(); widget.controller.addListener(_sync); }
  void _sync() {
    final s = widget.controller.settings;
    if (_nameCtrl.text != s.deviceName && !_nameCtrl.selection.isValid) _nameCtrl.text = s.deviceName;
    if (_nameCtrl.text.isEmpty && s.deviceName.isNotEmpty) _nameCtrl.text = s.deviceName;
    if (_portCtrl.text.isEmpty) _portCtrl.text = s.tcpPort.toString();
  }
  @override void dispose() { widget.controller.removeListener(_sync); _nameCtrl.dispose(); _portCtrl.dispose(); super.dispose(); }
  @override Widget build(BuildContext context) {
    final c = widget.controller; final XferSettings s = c.settings; final cs = Theme.of(context).colorScheme; final tt = Theme.of(context).textTheme;
    return ListView(padding: const EdgeInsets.fromLTRB(16, 12, 16, 24), children: [
      Text('Settings', style: tt.headlineSmall?.copyWith(fontWeight: FontWeight.w600)), const SizedBox(height: 12),
      Card(child: Padding(padding: const EdgeInsets.all(16), child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
        Text('General', style: tt.titleMedium), const SizedBox(height: 12),
        TextField(controller: _nameCtrl, decoration: const InputDecoration(labelText: 'Device Name', border: OutlineInputBorder()), onSubmitted: (v) => c.updateSettings(s.copyWith(deviceName: v))),
        const SizedBox(height: 12),
        DropdownButtonFormField<String>(value: s.theme, decoration: const InputDecoration(labelText: 'Appearance', border: OutlineInputBorder()), items: const [DropdownMenuItem(value: 'system', child: Text('Follow System')), DropdownMenuItem(value: 'light', child: Text('Light')), DropdownMenuItem(value: 'dark', child: Text('Dark'))], onChanged: (v) { if (v != null) c.updateSettings(s.copyWith(theme: v)); }),
        const SizedBox(height: 12),
        TextField(controller: _portCtrl, keyboardType: TextInputType.number, decoration: const InputDecoration(labelText: 'TCP Port (1024–65535)', border: OutlineInputBorder()), onSubmitted: (v) { final p = int.tryParse(v.trim()); if (p != null && p >= 1024 && p <= 65535) c.updateSettings(s.copyWith(tcpPort: p)); }),
      ]))),
      const SizedBox(height: 12),
      Card(child: Padding(padding: const EdgeInsets.all(16), child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
        Text('Security', style: tt.titleMedium), const SizedBox(height: 12),
        DropdownButtonFormField<int>(value: s.cryptoMode, decoration: const InputDecoration(labelText: 'Encryption Mode', border: OutlineInputBorder()), items: const [DropdownMenuItem(value: 0, child: Text('None (Plaintext)')), DropdownMenuItem(value: 1, child: Text('In-Transit (XChaCha20)')), DropdownMenuItem(value: 2, child: Text('At-Rest (.xferenc)'))], onChanged: (v) { if (v != null) c.updateSettings(s.copyWith(cryptoMode: v)); }),
        const SizedBox(height: 12),
        DropdownButtonFormField<int>(value: s.integrityMode, decoration: const InputDecoration(labelText: 'Integrity Mode', border: OutlineInputBorder()), items: const [DropdownMenuItem(value: 0, child: Text('Full XXH3-64')), DropdownMenuItem(value: 1, child: Text('Fast TCP (No Hash)')), DropdownMenuItem(value: 2, child: Text('AEAD-Only (Faster)'))], onChanged: (v) { if (v != null) c.updateSettings(s.copyWith(integrityMode: v)); }),
        const SizedBox(height: 12),
        DropdownButtonFormField<int>(value: s.conflictPolicy, decoration: const InputDecoration(labelText: 'File Conflict Policy', border: OutlineInputBorder()), items: const [DropdownMenuItem(value: 0, child: Text('Auto-Rename')), DropdownMenuItem(value: 1, child: Text('Overwrite')), DropdownMenuItem(value: 2, child: Text('Skip')), DropdownMenuItem(value: 3, child: Text('Ask Every Time'))], onChanged: (v) { if (v != null) c.updateSettings(s.copyWith(conflictPolicy: v)); }),
      ]))),
      const SizedBox(height: 12),
      Card(child: Padding(padding: const EdgeInsets.all(16), child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
        Text('Performance', style: tt.titleMedium), const SizedBox(height: 12),
        DropdownButtonFormField<int>(value: s.poolMib <= 32 ? 32 : (s.poolMib <= 64 ? 64 : 128), decoration: const InputDecoration(labelText: 'RAM Pool Budget', border: OutlineInputBorder()), items: const [DropdownMenuItem(value: 32, child: Text('32 MiB')), DropdownMenuItem(value: 64, child: Text('64 MiB')), DropdownMenuItem(value: 128, child: Text('128 MiB'))], onChanged: (v) { if (v != null) c.updateSettings(s.copyWith(poolMib: v)); }),
        const SizedBox(height: 12),
        DropdownButtonFormField<int>(value: s.maxChannels.clamp(1, 4), decoration: const InputDecoration(labelText: 'Max Parallel Channels', border: OutlineInputBorder()), items: const [DropdownMenuItem(value: 1, child: Text('1 channel')), DropdownMenuItem(value: 2, child: Text('2 channels')), DropdownMenuItem(value: 3, child: Text('3 channels')), DropdownMenuItem(value: 4, child: Text('4 channels'))], onChanged: (v) { if (v != null) c.updateSettings(s.copyWith(maxChannels: v)); }),
        SwitchListTile(contentPadding: EdgeInsets.zero, title: const Text('Adaptive LZ4 Compression'), value: s.enableLz4, onChanged: (v) => c.updateSettings(s.copyWith(enableLz4: v))),
        SwitchListTile(contentPadding: EdgeInsets.zero, title: const Text('Resume Checkpoints'), value: s.enableResume, onChanged: (v) => c.updateSettings(s.copyWith(enableResume: v))),
        SwitchListTile(contentPadding: EdgeInsets.zero, title: const Text('Async Finalizer (fsync)'), value: s.enableAsyncFinalize, onChanged: (v) => c.updateSettings(s.copyWith(enableAsyncFinalize: v))),
      ]))),
      const SizedBox(height: 12),
      Padding(padding: const EdgeInsets.symmetric(horizontal: 4), child: Text('XFER Android ${c.version} · Protocol 1.0 · MIT License', style: tt.bodySmall?.copyWith(color: cs.onSurfaceVariant), textAlign: TextAlign.center)),
    ]);
  }
}
