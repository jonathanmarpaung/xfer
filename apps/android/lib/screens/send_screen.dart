import 'package:flutter/material.dart';
import '../models/xfer_models.dart';
import '../state/xfer_controller.dart';
import '../widgets/security_dialogs.dart';

class SendScreen extends StatefulWidget { const SendScreen({super.key, required this.controller}); final XferController controller; @override State<SendScreen> createState() => _SendScreenState(); }
class _SendScreenState extends State<SendScreen> {
  final TextEditingController _targetCtrl = TextEditingController();
  @override void initState() { super.initState(); _targetCtrl.text = widget.controller.target; widget.controller.addListener(_syncTarget); }
  void _syncTarget() { final t = widget.controller.target; if (_targetCtrl.text != t) _targetCtrl.value = TextEditingValue(text: t, selection: TextSelection.collapsed(offset: t.length)); }
  @override void dispose() { widget.controller.removeListener(_syncTarget); _targetCtrl.dispose(); super.dispose(); }
  IconData _osIcon(int k) => k == 5 ? Icons.smartphone : ((k == 1 || k == 2 || k == 3) ? Icons.computer : Icons.devices);

  Future<void> _onSendNow() async {
    final c = widget.controller;
    if (c.settings.cryptoMode == 2) {
      final pass = await showDialog<String>(context: context, barrierDismissible: false, builder: (_) => const AtRestPassphraseDialog());
      if (pass == null || pass.isEmpty) return;
      await c.startSend(passphrase: pass); return;
    }
    await c.startSend();
  }

  @override Widget build(BuildContext context) {
    final c = widget.controller; final cs = Theme.of(context).colorScheme; final tt = Theme.of(context).textTheme;
    final canSend = c.queue.isNotEmpty && c.target.trim().isNotEmpty && !c.transfer.isActive;
    return ListView(padding: const EdgeInsets.fromLTRB(16, 12, 16, 24), children: [
      Text('Send Files', style: tt.headlineSmall?.copyWith(fontWeight: FontWeight.w600)),
      const SizedBox(height: 12),
      if (!c.isOnLocalNetwork) ...[
        Card(color: cs.secondaryContainer, child: const Padding(padding: EdgeInsets.all(12), child: Row(children: [Icon(Icons.wifi_off, size: 20), SizedBox(width: 12), Expanded(child: Text('Connect to Wi-Fi, Ethernet, or a hotspot to transfer over LAN.'))]))),
        const SizedBox(height: 12),
      ],
      Card(child: Padding(padding: const EdgeInsets.all(16), child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
        Row(children: [
          Expanded(child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
            Text('Files to Send', style: tt.titleMedium),
            Text(c.queue.isEmpty ? 'No files queued' : '${c.queue.length} item(s) · ${formatBytes(c.totalQueueBytes)}', style: tt.bodySmall?.copyWith(color: cs.onSurfaceVariant, fontFeatures: const [FontFeature.tabularFigures()])),
          ])),
          if (c.queue.isNotEmpty) TextButton(onPressed: c.clearQueue, child: const Text('Clear')),
        ]),
        const SizedBox(height: 12),
        Wrap(spacing: 8, runSpacing: 8, children: [
          FilledButton.tonalIcon(onPressed: c.pickFiles, icon: const Icon(Icons.note_add_outlined), label: const Text('Add Files')),
          FilledButton.tonalIcon(onPressed: c.pickFolder, icon: const Icon(Icons.create_new_folder_outlined), label: const Text('Add Folder')),
        ]),
        if (c.queue.isEmpty) ...[const SizedBox(height: 12), Text('Pick files or folders above, or use the Android Share menu from another app.', style: tt.bodySmall?.copyWith(color: cs.onSurfaceVariant))]
        else ...[
          const SizedBox(height: 8), const Divider(),
          for (int i = 0; i < c.queue.length; i++)
            ListTile(dense: true, contentPadding: EdgeInsets.zero,
              leading: Icon(c.queue[i].isDir ? Icons.folder_outlined : Icons.description_outlined),
              title: Text(c.queue[i].relPath, maxLines: 1, overflow: TextOverflow.ellipsis),
              subtitle: Text(c.queue[i].isDir ? 'Folder' : formatBytes(c.queue[i].size), style: const TextStyle(fontFeatures: [FontFeature.tabularFigures()])),
              trailing: IconButton(icon: const Icon(Icons.close, size: 18), onPressed: () => c.removeQueueItem(i))),
        ],
      ]))),
      const SizedBox(height: 12),
      Card(child: Padding(padding: const EdgeInsets.all(16), child: Column(crossAxisAlignment: CrossAxisAlignment.start, children: [
        Row(children: [Expanded(child: Text('Nearby Devices', style: tt.titleMedium)), IconButton(tooltip: 'Refresh nearby devices', icon: const Icon(Icons.refresh), onPressed: c.refreshPeers)]),
        if (c.peers.isEmpty) Text('No nearby XFER devices found yet. Make sure both devices share the same network.', style: tt.bodySmall?.copyWith(color: cs.onSurfaceVariant))
        else for (final PeerInfo p in c.peers)
          ListTile(dense: true, contentPadding: EdgeInsets.zero, leading: Icon(_osIcon(p.osKind)),
            title: Text(p.name, maxLines: 1, overflow: TextOverflow.ellipsis),
            subtitle: Text('${p.osLabel} · ${p.ip}:${p.port}', style: const TextStyle(fontFeatures: [FontFeature.tabularFigures()])),
            onTap: () => c.setTarget('${p.ip}:${p.port}')),
      ]))),
      const SizedBox(height: 12),
      Card(child: Padding(padding: const EdgeInsets.all(16), child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
        Text('Destination', style: tt.titleMedium), const SizedBox(height: 12),
        Row(children: [
          Expanded(child: TextField(controller: _targetCtrl, onChanged: c.setTarget, decoration: const InputDecoration(labelText: 'IP:47911 or xfer://v1?...', border: OutlineInputBorder(), isDense: true))),
          const SizedBox(width: 8),
          IconButton.filledTonal(tooltip: 'Scan QR Code', icon: const Icon(Icons.qr_code_scanner), onPressed: c.scanQr),
        ]),
        const SizedBox(height: 16),
        FilledButton.icon(onPressed: canSend ? _onSendNow : null, icon: const Icon(Icons.send), label: const Text('Send Now')),
      ]))),
    ]);
  }
}
