import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:mova/main.dart';

void main() {
  testWidgets('el registro exige relación y celular y envía el contacto del adulto', (tester) async {
    tester.view.physicalSize = const Size(600, 1600);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);
    Map<String, dynamic>? registered;
    await tester.pumpWidget(MaterialApp(home: SignupScreen(
      onBack: () {},
      onCreate: ({String? name, required String email, String? age, String? phone}) {},
      register: (data) async => registered = data,
    )));
    Future<void> enter(String hint, String text) async {
      final field = find.byWidgetPredicate((w) => w is TextField && w.decoration?.hintText == hint);
      await tester.ensureVisible(field);
      await tester.enterText(field, text);
    }
    await enter('Ej. María González', 'Erick Morales');
    await enter('Ej. Carlos', 'Carlos');
    await enter('tu@correo.com', 'tutor@example.com');
    await enter('Entre 10 y 128 caracteres', 'MovaTest2026!');
    final submit = find.byType(FilledButton);
    await tester.ensureVisible(submit);
    await tester.tap(submit); await tester.pumpAndSettle();
    expect(registered, isNull);
    await enter('Ej. Madre, padre o tutor', 'Padre');
    await tester.ensureVisible(submit);
    await tester.tap(submit); await tester.pumpAndSettle();
    expect(registered, isNull);
    await enter('12345678', '12345678');
    await tester.ensureVisible(submit);
    await tester.tap(submit); await tester.pumpAndSettle();
    expect(registered?['name'], 'Erick Morales');
    expect(registered?['relationship'], 'Padre');
    expect(registered?['phone'], '+56912345678');
    expect(tester.takeException(), isNull);
  });
}
