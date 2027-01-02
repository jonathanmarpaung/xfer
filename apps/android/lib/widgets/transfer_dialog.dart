import 'package:flutter/material.dart';
import '../models/xfer_models.dart';

class TransferOverlay extends StatelessWidget {
  const TransferOverlay({super.key, required this.state, required this.samples, required this.onPauseResume, required this.onCancel});
  final TransferState state; final List<int> samples; final VoidCallback onPauseResume, onCancel;
  @override Widget build(BuildContext context) {
    final cs = Theme.of(context).colorScheme; final tt = Theme.of(context).textTheme;
    final bp = state.totalBytes > 0 ? (state.diskBytesDone / state.totalBytes).clamp(0.0, 1.0) : 0.0;
    final fp = state.totalFiles > 0 ? (state.filesDone / state.totalFiles).clamp(0.0, 1.0) : 0.0;
    const tnum = TextStyle(fontFeatures: [FontFeature.tabularFigures()]);
    return Positioned.fill(child: ColoredBox(color: Colors.black54, child: Center(child: ConstrainedBox(constraints: const BoxConstraints(maxWidth: 420), child: Card(margin: const EdgeInsets.all(20), child: Padding(padding: const EdgeInsets.all(20), child: Column(mainAxisSize: MainAxisSize.min, crossAxisAlignment: CrossAxisAlignment.stretch, children: [
      Text(state.isExporting ? 'Exporting to Downloads/XFER...' : stateName(state.stateCode), style: tt.titleLarge),
      const SizedBox(height: 16), LinearProgressIndicator(value: state.isExporting ? null : bp), const SizedBox(height: 6),
      Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [Text('${formatBytes(state.diskBytesDone)} / ${formatBytes(state.totalBytes)}', style: tt.bodySmall?.merge(tnum)), Text('${formatBytes(state.netBps)}/s', style: tt.bodySmall?.merge(tnum))]),
      const SizedBox(height: 12), LinearProgressIndicator(value: state.isExporting ? null : fp, color: const Color(0xFF16A34A)), const SizedBox(height: 6),
      Row(mainAxisAlignment: MainAxisAlignment.spaceBetween, children: [Text('${state.filesDone} / ${state.totalFiles} files', style: tt.bodySmall?.merge(tnum)), Text('ETA ${formatEta(state.etaSeconds)}', style: tt.bodySmall?.merge(tnum))]),
      const SizedBox(height: 12), SizedBox(height: 76, child: CustomPaint(painter: _SparklinePainter(samples: samples, color: cs.primary))), const SizedBox(height: 8),
      Text('${state.activeChannels} channel(s) · ${state.isAtRest ? 'At-Rest (.xferenc)' : (state.isEncrypted ? 'Encrypted' : 'Plaintext')}', style: tt.bodySmall?.copyWith(color: cs.onSurfaceVariant), textAlign: TextAlign.center),
      const SizedBox(height: 16),
      Row(mainAxisAlignment: MainAxisAlignment.end, children: [
        OutlinedButton(onPressed: state.isExporting ? null : onPauseResume, child: Text(state.isPaused ? 'Resume' : 'Pause')),
        const SizedBox(width: 8),
        FilledButton(style: FilledButton.styleFrom(backgroundColor: cs.error, foregroundColor: cs.onError), onPressed: state.isExporting ? null : onCancel, child: const Text('Cancel')),
      ]),
    ])))))));
  }
}

class _SparklinePainter extends CustomPainter {
  const _SparklinePainter({required this.samples, required this.color});
  final List<int> samples; final Color color;
  @override void paint(Canvas canvas, Size size) {
    canvas.drawLine(Offset(0, size.height - 0.5), Offset(size.width, size.height - 0.5), Paint()..color = Colors.grey.withValues(alpha: 0.25)..strokeWidth = 1);
    if (samples.length < 2) return;
    int mx = 1; for (final v in samples) { if (v > mx) { mx = v; } }
    final path = Path();
    for (int i = 0; i < samples.length; i++) {
      final x = (i / (samples.length - 1)) * size.width;
      final y = size.height - (samples[i] / mx) * (size.height - 8) - 4;
      if (i == 0) { path.moveTo(x, y); } else { path.lineTo(x, y); }
    }
    canvas.drawPath(path, Paint()..color = color..strokeWidth = 2.5..style = PaintingStyle.stroke);
  }
  @override bool shouldRepaint(covariant _SparklinePainter old) => old.samples != samples || old.color != color;
}
