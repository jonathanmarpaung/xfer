import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../models/xfer_models.dart';
import '../screens/receive_screen.dart';
import '../screens/send_screen.dart';
import '../screens/settings_screen.dart';
import '../screens/vault_screen.dart';
import '../state/xfer_controller.dart';
import 'security_dialogs.dart';
import 'transfer_dialog.dart';

class HomeShell extends StatefulWidget { const HomeShell({super.key, required this.controller}); final XferController controller; @override State<HomeShell> createState() => _HomeShellState(); }
class _HomeShellState extends State<HomeShell> {
  bool _modalBusy = false;
  @override void initState() { super.initState(); widget.controller.addListener(_onChanged); }
  @override void dispose() { widget.controller.removeListener(_onChanged); super.dispose(); }
  void _onChanged() {
    if (!mounted) return; final c = widget.controller;
    if (c.hasPendingToast) {
      final t = c.consumeToast()!;
      if (t.text.isNotEmpty) {
        WidgetsBinding.instance.addPostFrameCallback((_) {
          if (!mounted) return;
          ScaffoldMessenger.of(context).showSnackBar(SnackBar(
            content: Text(t.text),
            duration: Duration(seconds: t.isError ? 10 : 4),
            backgroundColor: t.isError ? Theme.of(context).colorScheme.error : null,
            action: (t.details != null && t.details!.isNotEmpty)
                ? SnackBarAction(
                    label: 'Details',
                    textColor: Theme.of(context).colorScheme.onError,
                    onPressed: () {
                      if (!mounted) { return; }
                      _showErrorDetails(t.details!);
                    },
                  )
                : null,
          ));
        });
      }
    }
    if (!_modalBusy && (c.hasPendingSas || c.hasPendingConflict)) _pumpModals();
    setState(() {});
  }
  void _showErrorDetails(String details) {
    showDialog<void>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Error Details'),
        content: SingleChildScrollView(child: SelectableText(details, style: const TextStyle(fontFamily: 'monospace', fontSize: 12))),
        actions: [
          TextButton(
            onPressed: () {
              Clipboard.setData(ClipboardData(text: details));
              Navigator.of(ctx).pop();
              if (mounted) {
                ScaffoldMessenger.of(context).showSnackBar(const SnackBar(content: Text('Error log copied to clipboard.')));
              }
            },
            child: const Text('Copy Log'),
          ),
          FilledButton(onPressed: () => Navigator.of(ctx).pop(), child: const Text('Close')),
        ],
      ),
    );
  }
  Future<void> _pumpModals() async {
    _modalBusy = true; final c = widget.controller;
    try {
      while (mounted && (c.hasPendingSas || c.hasPendingConflict)) {
        if (c.hasPendingSas) {
          final p = c.consumeSas()!;
          if (!mounted) { break; }
          final res = await showDialog<SasResult>(context: context, barrierDismissible: false, builder: (_) => SasDialog(prompt: p));
          await c.confirmAuth(accepted: res?.accepted ?? false, remember: res?.remember ?? false, fingerprint: p.fingerprint);
        } else if (c.hasPendingConflict) {
          final p = c.consumeConflict()!;
          if (!mounted) { break; }
          final dec = await showDialog<int>(context: context, barrierDismissible: false, builder: (_) => ConflictDialog(prompt: p));
          await c.resolveConflict(p.fileId, dec ?? 2);
        }
      }
    } finally { _modalBusy = false; }
  }
  @override Widget build(BuildContext context) {
    final c = widget.controller;
    final Widget body = c.tab == XferTab.send ? SendScreen(controller: c)
      : (c.tab == XferTab.receive ? ReceiveScreen(controller: c) : (c.tab == XferTab.vault ? VaultScreen(controller: c) : SettingsScreen(controller: c)));
    return Stack(children: [
      Scaffold(
        body: SafeArea(child: body),
        bottomNavigationBar: NavigationBar(
          selectedIndex: c.tab.index, onDestinationSelected: (i) => c.setTab(XferTab.values[i]),
          destinations: const [
            NavigationDestination(icon: Icon(Icons.upload_outlined), selectedIcon: Icon(Icons.upload), label: 'Send'),
            NavigationDestination(icon: Icon(Icons.download_outlined), selectedIcon: Icon(Icons.download), label: 'Receive'),
            NavigationDestination(icon: Icon(Icons.lock_outline), selectedIcon: Icon(Icons.lock), label: 'Vault'),
            NavigationDestination(icon: Icon(Icons.settings_outlined), selectedIcon: Icon(Icons.settings), label: 'Settings'),
          ],
        ),
      ),
      if (c.transfer.shouldShowDialog) TransferOverlay(state: c.transfer, samples: c.speedSamples, onPauseResume: c.togglePause, onCancel: () => c.cancelSession(keepPartial: true)),
    ]);
  }
}
