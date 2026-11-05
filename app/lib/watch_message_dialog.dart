import 'package:flutter/material.dart';

class WatchMessageDialog extends StatefulWidget {
  const WatchMessageDialog({super.key, required this.onSend, required this.accent,
    required this.background});
  final Future<void> Function(String message) onSend;
  final Color accent, background;

  @override
  State<WatchMessageDialog> createState() => _WatchMessageDialogState();
}

class _WatchMessageDialogState extends State<WatchMessageDialog> {
  final _message = TextEditingController();
  bool _sending = false;
  String? _error;

  @override
  void dispose() {
    _message.dispose();
    super.dispose();
  }

  Future<void> _send() async {
    if (_sending) return;
    final text = _message.text.trim();
    if (text.isEmpty) {
      setState(() => _error = 'Escribe una pregunta para el reloj.');
      return;
    }
    setState(() { _sending = true; _error = null; });
    try {
      await widget.onSend(text);
      if (mounted) Navigator.pop(context, true);
    } catch (error) {
      if (mounted) {
        setState(() => _error = error.toString().replaceFirst('Exception: ', ''));
      }
    } finally {
      if (mounted) setState(() => _sending = false);
    }
  }

  @override
  Widget build(BuildContext context) => PopScope(
    canPop: !_sending,
    child: AlertDialog(
      backgroundColor: widget.background,
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(24)),
      title: const Text('Mensaje al reloj', style: TextStyle(
        color: Color(0xff1a1a2e), fontWeight: FontWeight.w800)),
      content: Column(mainAxisSize: MainAxisSize.min, children: [
        const Text('Envía una pregunta breve. Podrá responder con 👍 o 👎.',
          style: TextStyle(color: Color(0xff68677e), fontSize: 13)),
        const SizedBox(height: 16),
        TextField(
          controller: _message, autofocus: true, enabled: !_sending,
          minLines: 2, maxLines: 3, maxLength: 80,
          textCapitalization: TextCapitalization.sentences,
          decoration: InputDecoration(labelText: 'Tu mensaje',
            hintText: '¿Estás bien? ¿Llegaste?', errorText: _error,
            filled: true, fillColor: Colors.white,
            border: OutlineInputBorder(borderRadius: BorderRadius.circular(15)),
            focusedBorder: OutlineInputBorder(borderRadius: BorderRadius.circular(15),
              borderSide: BorderSide(color: widget.accent))),
        ),
      ]),
      actions: [
        TextButton(onPressed: _sending ? null : () => Navigator.pop(context),
          child: const Text('Cancelar')),
        FilledButton.icon(onPressed: _sending ? null : _send,
          style: FilledButton.styleFrom(backgroundColor: widget.accent,
            foregroundColor: Colors.white,
            shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(13))),
          icon: const Icon(Icons.send_rounded, size: 18),
          label: Text(_sending ? 'Enviando…' : 'Enviar')),
      ],
    ),
  );
}
