import 'dart:async';
import 'dart:convert';
import 'dart:math' as math;
import 'package:flutter/foundation.dart';
import 'package:flutter/material.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import 'package:permission_handler/permission_handler.dart';
import 'api_connection.dart';
import 'mova_api.dart';

// Shared with firmware/twatch-s3/include/MovaProtocol.h. Never send Wi-Fi through the API.
const movaSetupService = 'df420001-7c58-4f43-985b-f4bfc4d8a611';
const movaSetupWrite = 'df420002-7c58-4f43-985b-f4bfc4d8a611';
const movaSetupStatus = 'df420003-7c58-4f43-985b-f4bfc4d8a611';

class WatchProvisioningDialog extends StatefulWidget {
  const WatchProvisioningDialog(
      {super.key,
      required this.code,
      required this.api,
      required this.profileId,
      this.expectedDeviceId,
      this.onProvisioned});
  final String code, profileId;
  final String? expectedDeviceId;
  final MovaApi api;
  final ValueChanged<String>? onProvisioned;
  @override
  State<WatchProvisioningDialog> createState() =>
      _WatchProvisioningDialogState();
}

class _WatchProvisioningDialogState extends State<WatchProvisioningDialog> {
  final _ssid = TextEditingController(), _password = TextEditingController();
  BluetoothDevice? _device;
  BluetoothCharacteristic? _write, _status;
  Map<String, dynamic>? _identity;
  String _message =
      'Activa Configurar Wi-Fi en el reloj. Mantén el teléfono cerca y acepta el enlace Bluetooth con el código del reloj.';
  bool _busy = false, _notFound = false;

  @override
  void dispose() {
    _ssid.dispose();
    _password.dispose();
    unawaited(_device?.disconnect() ?? Future<void>.value());
    super.dispose();
  }

  Future<Map<String, dynamic>> _readStatus() async {
    final data = await _status!.read(timeout: 20);
    final value = jsonDecode(utf8.decode(data));
    if (value is! Map<String, dynamic> || value['v'] != 1) {
      throw Exception('Firmware MOVA incompatible');
    }
    return value;
  }

  Future<void> _connect() async {
    if (kIsWeb || !await FlutterBluePlus.isSupported) {
      throw Exception('Se necesita un teléfono con Bluetooth LE.');
    }
    // The plugin defaults to debug logging, which can include characteristic payloads.
    await FlutterBluePlus.setLogLevel(LogLevel.none);
    if (defaultTargetPlatform == TargetPlatform.android) {
      await [
        Permission.bluetoothScan,
        Permission.bluetoothConnect,
        Permission.locationWhenInUse
      ].request();
    }
    await FlutterBluePlus.adapterState
        .where((s) => s != BluetoothAdapterState.unknown)
        .first
        .timeout(const Duration(seconds: 10))
        .then((s) {
      if (s != BluetoothAdapterState.on) {
        throw Exception('Enciende Bluetooth en el teléfono.');
      }
    });
    BluetoothDevice? found;
    final sub = FlutterBluePlus.onScanResults.listen((results) {
      for (final result in results) {
        if (result.advertisementData.advName == 'MOVA-${widget.code}') {
          found = result.device;
        }
      }
    });
    try {
      await FlutterBluePlus.startScan(
          withServices: [Guid(movaSetupService)],
          timeout: const Duration(seconds: 12));
      final until = DateTime.now().add(const Duration(seconds: 13));
      while (found == null && mounted && DateTime.now().isBefore(until)) {
        await Future<void>.delayed(const Duration(milliseconds: 200));
      }
    } finally {
      await FlutterBluePlus.stopScan();
      await sub.cancel();
    }
    if (found == null) {
      _notFound = true;
      throw Exception(
          'No encontramos ese reloj por Bluetooth. Abre su configuración y revisa el código.');
    }
    if (!mounted) return;
    _device = found;
    await found!.connect(timeout: const Duration(seconds: 20));
    final services = await found!.discoverServices();
    for (final service in services) {
      if (service.uuid != Guid(movaSetupService)) continue;
      for (final c in service.characteristics) {
        if (c.uuid == Guid(movaSetupWrite)) _write = c;
        if (c.uuid == Guid(movaSetupStatus)) _status = c;
      }
    }
    if (_write == null || _status == null) {
      throw Exception('El reloj no tiene el servicio MOVA de configuración.');
    }
  }

  Future<void> _validateDevice() async {
    // An authenticated, encrypted read triggers the iOS pairing dialog; there is no iOS createBond API.
    final info = await _readStatus();
    if (info['code'] != widget.code) {
      throw Exception('El código cambió. Vuelve a iniciar la configuración.');
    }
    final existing = info['deviceId'] as String? ?? '';
    if (widget.expectedDeviceId != null &&
        existing != widget.expectedDeviceId) {
      throw Exception('Este reloj no corresponde al dispositivo seleccionado.');
    }
    if (widget.expectedDeviceId == null &&
        existing.isNotEmpty &&
        _identity?['deviceId'] != existing) {
      final devices = await widget.api.get('/api/devices') as List;
      if (devices.any((device) => device['id'] == existing)) {
        throw Exception(
            'Este reloj ya está vinculado en tu cuenta. Selecciónalo y abre Wi-Fi del reloj.');
      }
      if (!mounted) return;
      setState(() => _message =
          'El reloj conserva un enlace anterior. Comprobando su revocación con la API…');
      await _sendConfiguration({'recover': true}, completedPhase: 'unpaired');
    }
  }

  Future<Map<String, dynamic>> _sendConfiguration(
      Map<String, dynamic> extra, {required String completedPhase}) async {
    final request = DateTime.now().microsecondsSinceEpoch.toRadixString(16);
    final payload = utf8.encode('\n${jsonEncode({
          'v': 1,
          'request': request,
          'code': widget.code,
          'ssid': _ssid.text,
          'password': _password.text,
          'apiUrl': ApiConnection.url,
          ...extra,
        })}\n');
    // Wi-Fi credentials travel only over authenticated BLE, never via the API.
    for (var offset = 0; offset < payload.length; offset += 20) {
      await _write!.write(
          payload.sublist(offset, math.min(offset + 20, payload.length)),
          withoutResponse: false);
    }
    final until = DateTime.now().add(const Duration(seconds: 50));
    while (mounted && DateTime.now().isBefore(until)) {
      await Future<void>.delayed(const Duration(milliseconds: 700));
      final status = await _readStatus();
      if (status['request'] != request) continue;
      if (status['phase'] == completedPhase) return status;
      if (status['phase'] == 'error') {
        throw Exception(status['error'] ?? 'No se pudo configurar el reloj.');
      }
    }
    throw Exception(
        'No llegó confirmación del reloj. Revisa la conexión antes de reintentar.');
  }

  Future<void> _provision() async {
    if (_busy) return;
    final ssid = _ssid.text;
    final password = _password.text;
    if (utf8.encode(ssid).isEmpty ||
        utf8.encode(ssid).length > 32 ||
        !((utf8.encode(password).length >= 8 &&
                utf8.encode(password).length <= 63) ||
            RegExp(r'^[a-fA-F0-9]{64}$').hasMatch(password))) {
      setState(() => _message =
          'Ingresa una red de 2,4 GHz y su contraseña WPA/WPA2 (8 a 63 bytes o 64 dígitos hexadecimales).');
      return;
    }
    setState(() {
      _busy = true;
      _notFound = false;
      _message =
          'Conectando por Bluetooth. Si el sistema lo solicita, ingresa ${widget.code}.';
    });
    try {
      if (_device?.isConnected != true) await _connect();
      if (!mounted) return;
      await _validateDevice();
      if (!mounted) return;
      if (widget.expectedDeviceId == null && _identity == null) {
        final start = await widget.api.post('/api/pairings/start', {});
        final claimed = await widget.api.post('/api/pairings/claim', {
          'code': start['code'],
          'profileId': widget.profileId,
          'name': 'MOVA Kids',
        });
        final paired = await widget.api
            .post('/api/pairings/status', {'secret': start['secret']});
        _identity = {
          'deviceId': claimed['device']['id'],
          'token': paired['token']
        };
      }
      if (mounted) {
        setState(() => _message = 'El reloj está comprobando la red y la API…');
      }
      final status = await _sendConfiguration(
          Map<String, dynamic>.from(_identity ?? const {}), completedPhase: 'ready');
      if (!mounted) return;
      final deviceId = status['deviceId'] as String?;
      if (deviceId != null && deviceId.isNotEmpty) widget.onProvisioned?.call(deviceId);
      if (mounted) Navigator.pop(context, true);
    } catch (error) {
      if (mounted) {
        setState(
            () => _message = error.toString().replaceFirst('Exception: ', ''));
      }
    } finally {
      if (mounted) setState(() => _busy = false);
    }
  }

  @override
  Widget build(BuildContext context) => PopScope(
      canPop: !_busy,
      child: AlertDialog(
        backgroundColor: const Color(0xfff8f0ff),
        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(24)),
        title: const Text('Wi-Fi del reloj'),
        content: SingleChildScrollView(
            child: Column(mainAxisSize: MainAxisSize.min, children: [
          Text(_message),
          const SizedBox(height: 16),
          TextField(
              controller: _ssid,
              enabled: !_busy,
              autocorrect: false,
              decoration: const InputDecoration(
                  labelText: 'Nombre de red (SSID) · 2,4 GHz')),
          TextField(
              controller: _password,
              enabled: !_busy,
              obscureText: true,
              autocorrect: false,
              enableSuggestions: false,
              decoration: const InputDecoration(labelText: 'Contraseña Wi-Fi')),
          if (_busy)
            const Padding(
                padding: EdgeInsets.only(top: 14),
                child: LinearProgressIndicator()),
        ])),
        actions: [
          if (_notFound && widget.expectedDeviceId == null)
            TextButton(
                onPressed: _busy ? null : () => Navigator.pop(context, false),
                child: const Text('Vincular simulador web')),
          TextButton(
              onPressed: _busy ? null : () => Navigator.pop(context),
              child: const Text('Cerrar')),
          FilledButton(
              onPressed: _busy ? null : _provision,
              child: const Text('Conectar reloj')),
        ],
      ));
}
