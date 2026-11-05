import 'dart:async';
import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:mova/watch_message_dialog.dart';

void main() {
  Future<void> open(WidgetTester tester, Future<void> Function(String) send) async {
    await tester.pumpWidget(MaterialApp(home: Scaffold(body: Builder(
      builder: (context) => TextButton(onPressed: () => showDialog<bool>(
        context: context, builder: (_) => WatchMessageDialog(onSend: send,
          accent: const Color(0xfff590b8), background: const Color(0xfffff0f5))),
        child: const Text('Abrir'))))));
    await tester.tap(find.text('Abrir'));
    await tester.pumpAndSettle();
  }

  testWidgets('rechaza mensajes vacíos y envía una pregunta sin espacios sobrantes', (tester) async {
    String? sent;
    await open(tester, (text) async { sent = text; });
    await tester.tap(find.text('Enviar'));
    await tester.pumpAndSettle();
    expect(sent, isNull);
    expect(find.text('Escribe una pregunta para el reloj.'), findsOneWidget);
    await tester.enterText(find.byType(TextField), '  ¿Llegaste?  ');
    await tester.tap(find.text('Enviar'));
    await tester.pumpAndSettle();
    expect(sent, '¿Llegaste?');
    expect(find.byType(WatchMessageDialog), findsNothing);
  });

  testWidgets('bloquea doble envío y conserva el mensaje cuando falla la conexión', (tester) async {
    final pending = Completer<void>();
    var attempts = 0;
    await open(tester, (_) { attempts++; return pending.future; });
    await tester.enterText(find.byType(TextField), '¿Estás bien?');
    await tester.tap(find.text('Enviar'));
    await tester.pump();
    expect(find.text('Enviando…'), findsOneWidget);
    expect(tester.widget<FilledButton>(find.byType(FilledButton)).onPressed, isNull);
    pending.completeError(Exception('Sin conexión'));
    await tester.pumpAndSettle();
    expect(attempts, 1);
    expect(find.text('Sin conexión'), findsOneWidget);
    expect(tester.widget<TextField>(find.byType(TextField)).controller!.text, '¿Estás bien?');
    expect(find.text('Enviar'), findsOneWidget);
    expect(tester.takeException(), isNull);
  });
}
