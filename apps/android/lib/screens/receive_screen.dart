import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../models/xfer_models.dart';
import '../state/xfer_controller.dart';

class ReceiveScreen extends StatelessWidget {
  const ReceiveScreen({super.key, required this.controller});
  final XferController controller;
  @override Widget build(BuildContext context) {
    final c = controller; final t = c.transfer; final listening = t.isActive && t.isReceiving;
    final cs = Theme.of(context).colorScheme; final tt = Theme.of(context).textTheme;
    return ListView(padding: const EdgeInsets.fromLTRB(16, 12, 16, 24), children: [
      Text('Receive Files', style: tt.headlineSmall?.copyWith(fontWeight: FontWeight.w600)),
      const SizedBox(height: 12),
      Card(child: Padding(padding: const EdgeInsets.all(20), child: Column(children: [
        Icon(listening ? Icons.wifi_tethering : Icons.download_for_offline_outlined, size: 40, color: listening ? cs.primary : cs.onSurfaceVariant),
        const SizedBox(height: 12),
        Text(listening ? 'Listening on ${t.listeningIp ?? '0.0.0.0'}:${t.listeningPort}' : 'Standby', style: tt.titleMedium, textAlign: TextAlign.center),
        const SizedBox(height: 4),
        Text(listening ? 'Share the QR code or address with the sender.' : 'Saved to Downloads/XFER${c.availableBytes > 0 ? ' · ${formatBytes(c.availableBytes)} free' : ''}', style: tt.bodySmall?.copyWith(color: cs.onSurfaceVariant), textAlign: TextAlign.center),
        const SizedBox(height: 16),
        if (listening) FilledButton.icon(style: FilledButton.styleFrom(backgroundColor: cs.error, foregroundColor: cs.onError), onPressed: c.toggleReceive, icon: const Icon(Icons.stop), label: const Text('Stop Receiving'))
        else FilledButton.icon(onPressed: t.isActive ? null : c.toggleReceive, icon: const Icon(Icons.play_arrow), label: const Text('Start Receiving')),
      ]))),
      if (listening && c.qrPng != null) ...[
        const SizedBox(height: 12),
        Card(child: Padding(padding: const EdgeInsets.all(20), child: Column(children: [
          Text('QR Pairing', style: tt.titleMedium), const SizedBox(height: 12),
          Container(padding: const EdgeInsets.all(12), decoration: BoxDecoration(color: Colors.white, borderRadius: BorderRadius.circular(16)), child: Image.memory(c.qrPng!, width: 220, height: 220, filterQuality: FilterQuality.none)),
          if (t.pairingUri != null && t.pairingUri!.isNotEmpty) ...[
            const SizedBox(height: 12),
            SelectableText(t.pairingUri!, style: tt.bodySmall?.copyWith(fontFamily: 'monospace', color: cs.onSurfaceVariant), textAlign: TextAlign.center),
            const SizedBox(height: 12),
            OutlinedButton.icon(onPressed: () { Clipboard.setData(ClipboardData(text: t.pairingUri!)); ScaffoldMessenger.of(context).showSnackBar(const SnackBar(content: Text('Pairing URI copied to clipboard.'))); }, icon: const Icon(Icons.copy, size: 18), label: const Text('Copy URI')),
          ],
        ]))),
      ],
    ]);
  }
}
