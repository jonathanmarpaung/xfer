import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'state/xfer_controller.dart';
import 'widgets/home_shell.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  SystemChrome.setEnabledSystemUIMode(SystemUiMode.edgeToEdge);
  final controller = XferController(); controller.init();
  runApp(XferApp(controller: controller));
}
class XferApp extends StatelessWidget {
  const XferApp({super.key, required this.controller}); final XferController controller;
  @override Widget build(BuildContext context) => ListenableBuilder(
    listenable: controller,
    builder: (context, _) => MaterialApp(
      title: 'XFER', debugShowCheckedModeBanner: false,
      themeMode: controller.settings.theme == 'light' ? ThemeMode.light : (controller.settings.theme == 'dark' ? ThemeMode.dark : ThemeMode.system),
      theme: ThemeData(useMaterial3: true, colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xFF2563EB), brightness: Brightness.light)),
      darkTheme: ThemeData(useMaterial3: true, colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xFF3B82F6), brightness: Brightness.dark)),
      home: HomeShell(controller: controller),
    ),
  );
}
