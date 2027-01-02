import 'package:flutter/material.dart';
import '../models/xfer_models.dart';

class SasResult { const SasResult({required this.accepted, required this.remember}); final bool accepted, remember; }
class SasDialog extends StatefulWidget { const SasDialog({super.key, required this.prompt}); final SasPrompt prompt; @override State<SasDialog> createState() => _SasDialogState(); }
class _SasDialogState extends State<SasDialog> {
  bool _remember = false;
  @override Widget build(BuildContext context) {
    final cs = Theme.of(context).colorScheme; final fp = widget.prompt.fingerprint;
    return PopScope(canPop: false, child: AlertDialog(
      title: const Text('Verify Pairing Code'),
      content: Column(mainAxisSize: MainAxisSize.min, children: [
        const Text('Confirm this 6-digit code matches on both screens.'), const SizedBox(height: 16),
        Container(padding: const EdgeInsets.symmetric(horizontal: 20, vertical: 12), decoration: BoxDecoration(color: cs.surfaceContainerHighest, borderRadius: BorderRadius.circular(12)),
          child: Text(widget.prompt.formatted, style: const TextStyle(fontSize: 34, fontWeight: FontWeight.bold, letterSpacing: 6, fontFeatures: [FontFeature.tabularFigures()]))),
        if (fp != null && fp.isNotEmpty) ...[
          const SizedBox(height: 10),
          Text('Key: ${fp.substring(0, fp.length > 16 ? 16 : fp.length)}...', style: TextStyle(fontFamily: 'monospace', fontSize: 11, color: cs.onSurfaceVariant)),
          CheckboxListTile(dense: true, contentPadding: EdgeInsets.zero, value: _remember, onChanged: (v) => setState(() => _remember = v ?? false), title: const Text('Remember this device (TOFU)')),
        ],
      ]),
      actions: [
        OutlinedButton(onPressed: () => Navigator.of(context).pop(const SasResult(accepted: false, remember: false)), child: const Text('Reject')),
        FilledButton(onPressed: () => Navigator.of(context).pop(SasResult(accepted: true, remember: _remember)), child: const Text('Match & Continue')),
      ],
    ));
  }
}

class ConflictDialog extends StatelessWidget {
  const ConflictDialog({super.key, required this.prompt}); final ConflictPrompt prompt;
  @override Widget build(BuildContext context) {
    final cs = Theme.of(context).colorScheme;
    return PopScope(canPop: false, child: AlertDialog(
      title: const Text('File Already Exists'),
      content: Text('"${prompt.relPath}" already exists in the destination folder.'),
      actions: [
        TextButton(onPressed: () => Navigator.of(context).pop(2), child: const Text('Skip')),
        TextButton(style: TextButton.styleFrom(foregroundColor: cs.error), onPressed: () => Navigator.of(context).pop(1), child: const Text('Overwrite')),
        FilledButton(onPressed: () => Navigator.of(context).pop(0), child: const Text('Keep Both')),
      ],
    ));
  }
}

class AtRestPassphraseDialog extends StatefulWidget { const AtRestPassphraseDialog({super.key}); @override State<AtRestPassphraseDialog> createState() => _AtRestPassphraseDialogState(); }
class _AtRestPassphraseDialogState extends State<AtRestPassphraseDialog> {
  final TextEditingController _p1 = TextEditingController(), _p2 = TextEditingController(); String? _err;
  @override void dispose() { _p1.clear(); _p2.clear(); _p1.dispose(); _p2.dispose(); super.dispose(); }
  void _submit() {
    final a = _p1.text, b = _p2.text;
    if (a.isEmpty || a != b) { setState(() => _err = 'Passphrases are empty or do not match.'); return; }
    _p1.clear(); _p2.clear(); Navigator.of(context).pop(a);
  }
  @override Widget build(BuildContext context) => AlertDialog(
    title: const Text('At-Rest Passphrase'),
    content: Column(mainAxisSize: MainAxisSize.min, children: [
      const Text('Files will be encrypted as .xferenc before leaving this device.'), const SizedBox(height: 12),
      TextField(controller: _p1, obscureText: true, decoration: const InputDecoration(labelText: 'Passphrase', border: OutlineInputBorder())), const SizedBox(height: 10),
      TextField(controller: _p2, obscureText: true, decoration: InputDecoration(labelText: 'Confirm Passphrase', border: const OutlineInputBorder(), errorText: _err)),
    ]),
    actions: [
      TextButton(onPressed: () { _p1.clear(); _p2.clear(); Navigator.of(context).pop(null); }, child: const Text('Cancel')),
      FilledButton(onPressed: _submit, child: const Text('Encrypt & Send')),
    ],
  );
}
