import 'package:flutter_test/flutter_test.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'package:mova/api_connection.dart';

void main() {
  const migrate = bool.fromEnvironment('MOVA_RESET_CONNECTION');
  test('el cambio de despliegue reemplaza el servidor local y retira su sesión', () async {
    SharedPreferences.setMockInitialValues({
      'mova_api_url': 'http://anterior.local:3000',
      'mova_session': 'sesion-del-servidor-local',
      'otra_preferencia': 'conservar',
    });
    await ApiConnection.restore();
    final prefs = await SharedPreferences.getInstance();
    expect(ApiConnection.url, defaultMovaApiUrl);
    expect(prefs.getString('mova_session'), isNull);
    expect(prefs.getString('otra_preferencia'), 'conservar');
  }, skip: !migrate);

  test('la migración no vuelve a cerrar una sesión del servidor nuevo', () async {
    SharedPreferences.setMockInitialValues({
      'mova_api_url': defaultMovaApiUrl,
      'mova_session': 'sesion-del-servidor-nuevo',
    });
    await ApiConnection.restore();
    await ApiConnection.restore();
    final prefs = await SharedPreferences.getInstance();
    expect(prefs.getString('mova_session'), 'sesion-del-servidor-nuevo');
    // Subsequent manual connection choices remain supported after migration.
    await ApiConnection.save('https://otro-servidor.example');
    await ApiConnection.restore();
    expect(ApiConnection.url, 'https://otro-servidor.example');
  }, skip: !migrate);
}
