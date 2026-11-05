# API MOVA y modelo de datos

Base local: `http://localhost:3000`. JSON. El encabezado `Authorization: Bearer <token>` es obligatorio salvo para salud, registro, acceso, inicio/consulta de vinculación y canje legacy. Las respuestas no incluyen hashes de contraseña ni credenciales de otros dispositivos.

## Tablas (27)

| Área | Tablas | Relación |
|---|---|---|
| Cuentas | users, auth_sessions, user_settings | Sesiones con vencimiento y revocación; preferencias por usuario |
| Perfiles | profiles, profile_members, profile_settings | Propietario y miembros con rol owner/caregiver/viewer |
| Dispositivos | devices, device_pairings, pairing_requests | Reloj asociado a propietario y perfil; código temporal de un uso |
| Rutinas | tasks, task_completions | Horario y días de semana; cumplimiento independiente por fecha |
| Agenda | calendar_events | Eventos del perfil con inicio, fin y notas |
| Emociones | emotion_types, emotion_tags, emotion_entries, emotion_entry_tags | Catálogos, observaciones fechadas, notas, etiquetas y seguimiento |
| Avisos | sos_events, notifications, notification_reads | SOS abierto/confirmado y lectura independiente por usuario |
| Comunicación | emergency_contacts, device_queries | Contacto SOS por perfil y consultas con entrega, vencimiento y respuesta |
| Sincronización | wearable_states, wearable_syncs, telemetry_samples, device_locations | Estado actual, recepción histórica y muestras de sensores |
| Operación | audit_logs, schema_migrations | Auditoría básica de acciones y migraciones aplicadas |

Las relaciones usan claves foráneas e índices. Los registros emocionales anteriores permanecen. Tareas, eventos, perfiles y dispositivos se archivan para conservar historial. Las contraseñas usan scrypt con sal aleatoria; sesiones y credenciales de dispositivos se almacenan mediante hash SHA-256, nunca como el token original.

Los procesos de escritura se coordinan mediante procedimientos almacenados PL/pgSQL, documentados en [PROCEDURES.md](PROCEDURES.md).

## Acceso

| Método | Ruta | Cuerpo / resultado |
|---|---|---|
| GET | /health | Estado de API y conexión PostgreSQL |
| POST | /api/auth/register | email, password (10–128), name, relationship, phone (+56912345678), profileName, age opcional, diagnosis opcional; devuelve token, user, profile |
| POST | /api/auth/login | email, password; devuelve token y user |
| GET | /api/auth/me | Usuario de la sesión |
| POST | /api/auth/logout | Revoca sesión actual; 204 |
| POST | /api/auth/password | currentPassword, newPassword; revoca otras sesiones |
| POST | /api/pairings/start | Público; genera code de seis dígitos, qr, secret y expiresAt para el reloj |
| POST | /api/pairings/status | Público; secret; devuelve estado y credencial del reloj cuando está vinculado |
| POST | /api/pairings/claim | Usuario propietario; code, profileId, name opcional; vincula el reloj |
| POST | /api/pairings/redeem | code; devuelve token limitado al dispositivo y device |

Una sesión dura siete días. Los códigos de vinculación duran diez minutos, se canjean una vez y sustituyen la credencial previa del reloj. Registro, acceso y canje limitan los intentos por IP.

## Perfiles y dispositivos

- GET/POST `/api/profiles`: listar perfiles accesibles / crear con name, age, diagnosis.
- PATCH/DELETE `/api/profiles/:id`: editar name, age, diagnosis, photo / archivar.
- GET/POST `/api/profiles/:id/members`: listar / agregar usuario registrado mediante email y role (`caregiver` o `viewer`). Solo el propietario administra miembros.
- DELETE `/api/profiles/:id/members/:userId`: retirar miembro; no permite retirar propietario.
- GET/POST `/api/devices`: listar / registrar id, name, profileId. Identificador alfanumérico con guiones y guiones bajos.
- POST `/api/devices/:id/pairing`: generar código, solo propietario.
- DELETE `/api/devices/:id`: archivar e invalidar credencial, solo propietario.
- GET/PATCH `/api/profiles/:id/settings`: vibration, sound, lights, intensity (0–10).
- GET/PATCH `/api/settings`: preferencias del usuario; PATCH language.

Un viewer puede consultar, pero no modificar datos del perfil. El token del reloj solo permite consultar y enviar datos de su propio dispositivo; no administra cuentas o perfiles. Confirmar SOS requiere usuario con permiso de escritura.

## Tareas y agenda

- GET `/api/profiles/:id/tasks?date=AAAA-MM-DD`: `{date,tasks}` para los días programados; sin date usa el día actual del perfil.
- POST `/api/profiles/:id/tasks`: title, icon, time (`HH:MM`), weekdays (1=lunes, 7=domingo).
- PATCH/DELETE `/api/tasks/:id`: editar / archivar.
- PUT `/api/tasks/:id/completion`: done boolean, date opcional. Respuesta 204.
- GET/POST `/api/profiles/:id/calendar`: listar / crear title, startsAt, endsAt (ISO 8601), notes.
- PATCH/DELETE `/api/calendar/:id`: editar / archivar. Fin debe ser posterior al inicio.

## Emociones y sincronización

- GET `/api/catalog`: emociones y etiquetas válidas.
- POST `/api/profiles/:id/emotions`: mood (código o etiqueta), note opcional, tags opcional. Registro del teléfono sin seguimiento si no hay reloj seleccionado.
- GET `/api/profiles/:id/emotions` o `/api/devices/:id/emotions`: entries (50 por página), nextCursor, timezone, summary.day/week/month. `?before=<nextCursor>` obtiene la página siguiente. Los porcentajes son proporciones de registros, no de duración emocional.
- GET `/api/devices/:id/state`: payload, tasks actuales, settings, followUp, serverNow.
- PATCH `/api/devices/:id/state`: mood, note, tags, activities (objeto idTarea:boolean), sos, heartRate, steps, battery. Un mood produce una observación aunque repita el anterior.
- POST `/api/sync`: deviceId y payload con los mismos campos reconocidos; conserva el mensaje recibido y actualiza datos derivados.
- GET `/api/sync?deviceId=<id>&limit=50`: historial limitado a recursos autorizados, máximo 100.
- POST `/api/devices/:id/emotions/:entryId/prompt`: reclamar seguimiento vencido de forma idempotente.
- POST `/api/devices/:id/emotions/:entryId/answer`: stillFeeling boolean; repetir la misma respuesta es idempotente, cambiar una ya confirmada devuelve 409.

Un nuevo registro en el mismo reloj reemplaza un seguimiento pendiente anterior. El reloj consulta el estado y muestra el seguimiento después del plazo; la API no envía push. La zona de informes es America/Santiago. La persistencia de tareas está separada por fecha y compartida por los relojes de un perfil.

## Avisos y sensores

- GET `/api/profiles/:id/notifications`: avisos y read_at propio.
- POST `/api/notifications/:id/read`: marcar leído, 204.
- GET `/api/profiles/:id/sos`: historial con raised_at y acknowledged_at.
- GET `/api/devices/:id/telemetry`: últimas 100 muestras recibidas.

## Validación y pruebas

Errores JSON `{error}`: 400 entrada inválida, 401 sesión ausente/vencida, 403 permiso insuficiente, 404 recurso no disponible, 409 conflicto, 429 límite de intentos. Las actualizaciones compuestas de sincronización son transaccionales. Los ensayos prueban permisos, vinculación, tareas por fecha, agenda, emociones, seguimiento idempotente, límites de calendario chileno, paginación, SOS, preferencias, telemetría, lectura de avisos y revocación.

Los puertos, secretos y conexiones de Compose son de desarrollo. No se incluye envío SMTP, recuperación por correo ni entrega push. Existe firmware para T-Watch S3 en `firmware/twatch-s3`, cuya prueba física es independiente de su compilación. Los avisos SOS requieren que el cliente cuidador esté abierto y conectado para verlos. La auditoría no es un registro completo de todas las lecturas.

## Contacto SOS y consultas al reloj

| Método | Ruta | Autorización / resultado |
|---|---|---|
| GET | /api/profiles/:profileId/emergency-contact | Miembros del perfil; `{name,relationship,phone}` o null para cuentas antiguas incompletas |
| PUT | /api/profiles/:profileId/emergency-contact | Propietario; los tres campos obligatorios, celular en formato internacional |
| GET | /api/devices/:deviceId/queries | Miembros; últimos 50 registros, status pending/answered/expired y fechas de envío/entrega/respuesta |
| POST | /api/devices/:deviceId/queries | Propietario/cuidador; `{question}` de 1–80 caracteres, una pendiente por reloj, vence en 15 minutos; 201 |
| POST | /api/devices/:deviceId/queries/:queryId/delivered | Solo credencial del mismo reloj; confirma que mostró la consulta |
| POST | /api/devices/:deviceId/queries/:queryId/answer | Solo el mismo reloj; `{answer:true/false}`. Repetir la misma respuesta es idempotente; cambiarla da 409 |

`GET /api/devices/:deviceId/state` agrega `emergencyContact`, `pendingQuery` y `timezoneOffsetMinutes`. Los dos POST de recepción/respuesta devuelven el estado actualizado. Una consulta vencida no se presenta ni acepta respuesta; no se interpreta el silencio como «No». La respuesta crea exactamente un aviso para el tutor. SOS interrumpe las consultas; el seguimiento emocional espera su turno.

Las claves Wi-Fi no se envían a estas rutas ni se almacenan en PostgreSQL. El teléfono las entrega al firmware por BLE autenticado. Para el primer arranque sin internet, el teléfono usa las rutas actuales de vinculación como intermediario después de enlazarse por Bluetooth; el simulador mantiene su flujo de código generado por la API.

## Ubicación simulada para pruebas

- GET `/api/devices/:id/location`: última captura o null; acceso limitado al dispositivo/perfil autorizado.
- POST `/api/devices/:id/location`: usuario con permiso de escritura; latitude [-90,90], longitude [-180,180], accuracy [0,99999], observedAt ISO reciente y source exactamente `phone_simulated`. Guarda mediante procedimientos y evita reemplazar una captura por otra más antigua. El reloj no puede enviar datos haciéndose pasar por un teléfono.

La migración 005 agrega `device_locations`: una fila por dispositivo, sin historial de recorridos. No representa GPS del reloj físico.
