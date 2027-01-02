import 'package:flutter/material.dart';
import '../state/xfer_controller.dart';

class VaultScreen extends StatefulWidget { const VaultScreen({super.key, required this.controller}); final XferController controller; @override State<VaultScreen> createState() => _VaultScreenState(); }
class _VaultScreenState extends State<VaultScreen> {
  bool _isEncrypt = true, _obscure = true;
  final TextEditingController _passCtrl = TextEditingController(), _confirmCtrl = TextEditingController();
  @override void dispose() { _passCtrl.clear(); _confirmCtrl.clear(); _passCtrl.dispose(); _confirmCtrl.dispose(); super.dispose(); }
  Future<void> _run() async {
    final p1 = _passCtrl.text, p2 = _confirmCtrl.text;
    if (p1.isEmpty) { ScaffoldMessenger.of(context).showSnackBar(const SnackBar(content: Text('Enter a passphrase.'))); return; }
    if (_isEncrypt && p1 != p2) { ScaffoldMessenger.of(context).showSnackBar(const SnackBar(content: Text('Passphrases do not match.'))); return; }
    _passCtrl.clear(); _confirmCtrl.clear();
    await widget.controller.runVault(isEncrypt: _isEncrypt, passphrase: p1);
  }
  @override Widget build(BuildContext context) {
    final v = widget.controller.vault; final cs = Theme.of(context).colorScheme; final tt = Theme.of(context).textTheme;
    return ListView(padding: const EdgeInsets.fromLTRB(16, 12, 16, 24), children: [
      Text('Offline Vault (.xferenc)', style: tt.headlineSmall?.copyWith(fontWeight: FontWeight.w600)),
      const SizedBox(height: 4),
      Text('Argon2id + XChaCha20-Poly1305 encryption. Passphrases are never stored.', style: tt.bodySmall?.copyWith(color: cs.onSurfaceVariant)),
      const SizedBox(height: 12),
      Card(child: Padding(padding: const EdgeInsets.all(16), child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: [
        SegmentedButton<bool>(segments: const [ButtonSegment(value: true, label: Text('Encrypt'), icon: Icon(Icons.lock_outline)), ButtonSegment(value: false, label: Text('Decrypt'), icon: Icon(Icons.lock_open))], selected: {_isEncrypt}, onSelectionChanged: v.running ? null : (s) => setState(() => _isEncrypt = s.first)),
        const SizedBox(height: 16),
        TextField(controller: _passCtrl, enabled: !v.running, obscureText: _obscure, decoration: InputDecoration(labelText: 'Passphrase', border: const OutlineInputBorder(), suffixIcon: IconButton(icon: Icon(_obscure ? Icons.visibility_outlined : Icons.visibility_off_outlined), onPressed: () => setState(() => _obscure = !_obscure)))),
        if (_isEncrypt) ...[const SizedBox(height: 12), TextField(controller: _confirmCtrl, enabled: !v.running, obscureText: _obscure, decoration: const InputDecoration(labelText: 'Confirm Passphrase', border: OutlineInputBorder()))],
        if (v.running) ...[const SizedBox(height: 16), const LinearProgressIndicator()],
        if (v.message.isNotEmpty) ...[const SizedBox(height: 12), Text(v.message, style: tt.bodySmall?.copyWith(color: v.error ? cs.error : cs.onSurfaceVariant))],
        const SizedBox(height: 16),
        FilledButton.icon(onPressed: v.running ? null : _run, icon: Icon(_isEncrypt ? Icons.enhanced_encryption : Icons.no_encryption_gmailerrorred), label: Text(_isEncrypt ? 'Select File to Encrypt' : 'Select .xferenc to Decrypt')),
      ]))),
    ]);
  }
}
