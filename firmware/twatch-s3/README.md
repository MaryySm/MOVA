# MOVA para LILYGO T-Watch S3

Firmware nativo C++/Arduino y LVGL para **T-Watch S3 / ESP32-S3, pantalla ST7789 de 240 × 240, táctil FT6X36, PMU AXP2101**. Usa la biblioteca oficial de LILYGO fijada a una revisión concreta. No es un APK, una web ni una aplicación de Wear OS; inicia directamente en MOVA.

También existe el entorno **`twatch-2020-v3`** para el **T-Watch 2020 V3.0 / ESP32-D0WDQ6-V3, 16 MB de flash, 8 MB de PSRAM, táctil FT6336 y PMU AXP202**. Comparte las pantallas y la comunicación de MOVA, con controladores y pines propios. El chip ESP32 clásico no admite el binario compilado para ESP32-S3.

El entorno 2020 usa NimBLE-Arduino 1.4.3 con una conexión BLE como máximo. En este ESP32, Bluedroid dejó menos de 15 KB de memoria interna libre y TLS falló con `SSL - Memory allocation failed`, aunque Wi-Fi y NTP funcionaban. La PSRAM disponible no sustituye la memoria interna que requiere la configuración TLS del SDK. Mantén la validación de certificados; no uses `setInsecure()` para ocultar un error de memoria.

Para ese modelo, desde esta carpeta usa `pio run -e twatch-2020-v3` y `pio run -e twatch-2020-v3 --target upload`. Ese entorno admite únicamente HTTPS: configura `include/MovaRootCA.h` con la CA pública de la API antes de compilar. El teléfono entrega la URL de Render y la red Wi-Fi por Bluetooth. La conexión a Neon sigue pasando por la API; el reloj no recibe credenciales de PostgreSQL.

Antes de sustituir el software de un reloj nuevo, guarda un respaldo completo de su flash con esptool. Los archivos de `backups/` están excluidos de Git y pueden contener datos privados del dispositivo.

La app Flutter del tutor, la API Node y PostgreSQL siguen siendo los mismos componentes. El simulador React permanece para desarrollo y pruebas en navegador; no se instala en el ESP32.

## Compilar e instalar

1. Instala PlatformIO IDE desde las extensiones de Visual Studio Code.
2. Abre esta carpeta (`firmware/twatch-s3`) como proyecto de PlatformIO.
3. Ejecuta **Build**. Las fuentes Outfit y emojis convertidas están incluidas; no requieren conexión al arrancar.
4. Conecta el reloj mediante un cable USB con datos y ejecuta **Upload**. Esto reemplaza el firmware de fábrica: guarda antes su copia si necesitas recuperarlo.
5. Abre el monitor serie a 115200 para diagnosticar arranque. El programa no imprime contraseñas ni tokens.

Con la CLI de PlatformIO, desde esta carpeta:

```sh
pio run
pio device list
pio run --target upload
```

El resultado es `.pio/build/twatch-s3/firmware.bin`. Para una primera instalación utiliza Upload de PlatformIO, que también escribe el bootloader y las particiones correctas; no escribas solo ese archivo a una dirección arbitraria.

La configuración selecciona el T-Watch S3 de 16 MB de flash y 8 MB de PSRAM. No intercambiar con T-Watch 2020, T-Watch Ultra ni otra revisión sin comprobar primero sus controladores y conexiones. La variante LoRa no se utiliza para comunicarse con la API.

## Actualizar la app del iPhone

Desde `app`, ejecuta `flutter run -d ID_DEL_IPHONE` con Xcode y la firma que ya usabas. La actualización conserva los datos de la app normalmente; no necesitas desinstalarla primero. Bluetooth requiere la **app nativa**, no la página web. La declaración de permiso de Bluetooth ya está incluida.

## Primer enlace, sin Wi-Fi previo en el reloj

1. El reloj muestra un QR `mova://pair?code=123456` y un código de seis dígitos válido diez minutos. Este es el código de autorización Bluetooth; aún no depende de internet.
2. En el teléfono: inicia sesión y completa **Ajustes → Contacto SOS** si tu cuenta es anterior a esta actualización. En registros nuevos, nombre del adulto, relación y celular son obligatorios.
3. En **Ajustes → Dispositivo MOVA → Vincular reloj**, escanea el QR o ingresa el código.
4. Ingresa el nombre exacto de la red y su contraseña. El reloj admite redes personales de **2,4 GHz** con clave WPA/WPA2; no implementa portal cautivo ni autenticación empresarial.
5. Acepta el enlace Bluetooth del sistema e ingresa nuevamente el código si iOS lo solicita. La lectura/escritura BLE exige cifrado con autenticación y protección contra intermediarios.
6. El teléfono, que sí tiene internet, ejecuta el flujo existente `/pairings/start → claim → status` y entrega al reloj su credencial limitada, dirección API y configuración Wi-Fi. Nunca entrega su token de usuario al reloj.
7. El reloj se conecta, guarda la red verificada, consulta su estado por Wi-Fi y confirma al teléfono cuando responde la API. Luego cierra la ventana Bluetooth. El teléfono no funciona como puente permanente de internet.

iOS no permite a MOVA leer la contraseña guardada del Wi-Fi: el tutor debe ingresarla. «Compartir» significa transmitir la clave ingresada por Bluetooth al reloj.

El simulador web mantiene su enlace anterior con un código generado por la API. En la app nativa, si no aparece un reloj BLE, puedes elegir explícitamente **Vincular simulador web**.

## Redes recordadas y dirección de API

Guarda como máximo **cinco redes verificadas** en NVS. Repetir un SSID actualiza su clave sin duplicarlo. Una sexta red reemplaza la más antigua en el orden de configuración. Una clave incorrecta no elimina las redes guardadas. Al arrancar o perder conectividad recorre las redes recordadas; no necesita el teléfono para reconectarse.

Para añadir/cambiar una red, toca el reloj si está en reposo y mantén presionado el botón **Wi-Fi** de Inicio durante **cinco segundos continuos**. La cuenta regresiva se cancela al soltar o salir del botón. El acceso también está disponible en la esquina superior derecha de SOS. Abre directamente el QR y un código nuevo sin borrar el enlace, las redes verificadas ni el SOS pendiente. La solicitud puede interrumpir un intento de reconexión Wi-Fi; los reintentos automáticos se pausan durante la ventana de configuración.

Después abre **Ajustes → Dispositivo MOVA → Wi-Fi del reloj** en el dispositivo correspondiente del teléfono e ingresa/escanea ese código. Usa **Vincular reloj** solamente si aún no existe un enlace. La app comprueba el identificador para evitar configurar otro dispositivo. Cuando la API confirma la configuración, el reloj vuelve a Inicio o al SOS que estuviera pendiente.

Si el tutor ya eliminó el dispositivo de su cuenta mientras el reloj estaba sin internet, abre **Vincular reloj** con el código actual. La app detecta que conserva un identificador anterior y transmite primero el Wi-Fi por BLE para comprobar ese vínculo. El reloj consulta su servidor original con la credencial anterior: solo una respuesta 401/404 permite liberar la identidad local y continuar con una nueva vinculación en la misma sesión BLE. Una respuesta 200 conserva el enlace activo; un fallo de red/servidor no borra la identidad. Los registros históricos de PostgreSQL no se eliminan. Al terminar, la app selecciona el dispositivo nuevo.

La API debe ser accesible **desde el reloj**. `localhost`, `127.0.0.1` y `10.0.2.2` no apuntan al Mac desde el ESP32. Para las pruebas usa la IP privada de tu Mac o su nombre `.local`, en la misma red y sin aislamiento entre clientes. El firmware resuelve `.local` mediante mDNS en cada conexión. Si la red bloquea mDNS, usa una dirección privada válida. El teléfono conserva el ajuste de conexión; si cambia la dirección de la API hay que entregarla nuevamente al reloj.

`MOVA_ALLOW_LOCAL_HTTP=1` permite HTTP **solo hacia IP privadas** durante pruebas. Para una API pública usa HTTPS, copia `include/MovaRootCA.example.h` como `include/MovaRootCA.h` e incorpora la CA que firma su certificado. El firmware verifica certificados y hora; no incluye `setInsecure`. La CA pública no es una contraseña.

Las claves Wi-Fi y el token del reloj se guardan en NVS local; nunca en las tablas, los avisos ni las solicitudes HTTP de configuración. **Esta compilación de pruebas no habilita cifrado de flash/NVS**: una persona con acceso físico y herramientas puede extraerlos. La protección de almacenamiento y arranque requiere preparación adicional antes de distribuir el dispositivo.

## Consultas, emociones, tareas y SOS

- El tutor usa el **botón flotante de mensaje** en la app: pregunta de hasta 80 caracteres, por ejemplo «¿Estás bien?» o «¿Llegaste?».
- El reloj consulta la API con una pausa de 1,5 segundos entre lecturas y reutiliza la conexión HTTPS cuando el servidor lo permite. El tiempo real incluye red, API y actualización del teléfono; no es una conexión instantánea. Los comandos pendientes tienen prioridad sobre nuevas lecturas. Al mostrar la consulta confirma recepción. La pantalla conserva la pregunta arriba y los dos controles inferiores: 👍 verde y 👎 rojo.
- La respuesta se guarda mediante un procedimiento almacenado, registra fecha/hora y genera un aviso para el tutor. Reintentar la misma respuesta no duplica el aviso. La interfaz no confirma una respuesta que la API rechazó.
- Hay una consulta pendiente por reloj. Vence a los quince minutos; sin respuesta no significa «No». El teléfono muestra un aviso al llegar la respuesta, sin una lista de consultas en Ajustes. El transporte distingue entrega, respuesta y vencimiento internamente.
- Las actividades del perfil y el registro emocional utilizan las rutas actuales. El seguimiento sigue usando el plazo configurado en la API (30 segundos de prueba).
- Cada actividad tiene una casilla táctil independiente de 42 × 42 píxeles: tocar el texto no la completa.
- Orden de prioridad: **SOS → consulta del tutor → seguimiento emocional → pantalla habitual**.
- Tras 15 segundos sin interacción, el reloj muestra en grande el último estado registrado, con la hora arriba. Un toque vuelve a Inicio. El reposo es visual: mantiene activa la consulta a la API y cede ante SOS, consultas y seguimiento emocional. También está disponible en el simulador.
- En el T-Watch 2020 V3, tras 60 segundos sin contacto físico se apagan la retroiluminación y el panel ST7789 (display off/sleep in). El táctil, Wi-Fi y la consulta a la API permanecen activos. El primer contacto despierta la pantalla y se consume completo hasta levantar el dedo para no activar controles invisibles; un toque posterior permite interactuar normalmente. Una consulta nueva, un seguimiento recién solicitado o un SOS nuevo despiertan la pantalla y abren otro periodo de 60 segundos. Las consultas periódicas y el refresco de la hora no lo reinician. El controlador sigue procesando la interfaz y fuerza su redibujado al despertar. No es suspensión profunda del ESP32 ni una autonomía medida.

La política de apagado tiene una prueba independiente del hardware. Desde esta carpeta, con un compilador C++ disponible:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -I include test/display_idle_test.cpp -o /tmp/mova-display-idle-test
/tmp/mova-display-idle-test
```

Comprueba el límite de 60 segundos, la cancelación de acciones durante el contacto de despertar, las alertas, el contacto sostenido y el desbordamiento del contador de milisegundos. La verificación del panel y el táctil requiere además el reloj físico.
- Mantener SOS cuatro segundos muestra inmediatamente el contacto local. Sin internet indica que el envío está pendiente y lo reintenta. El aviso registrado solo se afirma después de confirmación de la API. El tutor debe confirmar el SOS desde el teléfono.
- El SOS pendiente se intenta enviar de inmediato y se reintenta cada dos segundos más la duración de la petición. La respuesta del envío actualiza la pantalla directamente, sin depender de una segunda consulta para mostrar la confirmación.
- El contacto SOS se actualiza al consultar la API y se conserva tras reiniciar. Antes de una primera sincronización no se inventa información faltante.
- La batería procede de la PMU y se envía una vez por minuto si el valor es válido. No se generan lecturas falsas de pulso o ubicación: el T-Watch S3 base no debe tratarse como si incluyera esos sensores.

Al desvincular en el teléfono se invalida la credencial de la API. En esta versión del firmware, para asignar físicamente un reloj ya configurado a una nueva vinculación se requiere restablecer su almacenamiento de prueba; no hay aún un asistente de cambio de propietario en el reloj.

## Qué se ha verificado y qué requiere el dispositivo

Se verifica la compilación para ESP32-S3, las pruebas HTTP/PostgreSQL (permisos, concurrencia, caducidad e idempotencia), las pruebas Flutter y el flujo visual del simulador. Eso no acredita por sí solo el comportamiento por radio del reloj físico.

Antes de usarlo en una prueba con el dispositivo, comprobar:

1. Pantalla, orientación y todos los puntos táctiles de esta revisión de hardware.
2. Enlace iPhone–reloj, rechazo de código incorrecto y cierre de ventana Bluetooth.
3. Clave Wi-Fi incorrecta, reinicio, cinco redes, sexta red y reconexión sin teléfono.
4. Llegada de consultas y ambas respuestas, incluida pérdida de red al responder.
5. Prioridad de SOS y contacto disponible sin Wi-Fi y después de reiniciar.
6. Autonomía, temperatura y estabilidad con Wi-Fi/Bluetooth/pantalla. La RAM indicada por el compilador es estática, no el consumo máximo en ejecución.

No se ha implementado deep sleep ni optimización final de batería, llamadas telefónicas, internet por LoRa, notificaciones push al iPhone ni rastreo GPS real del reloj base.

## Fuentes y licencias

- [Documentación oficial del T-Watch S3](https://wiki.lilygo.cc/products/t-watch-series/t-watch-s3/).
- [Biblioteca LILYGO fijada para esta compilación](https://github.com/Xinyuan-LilyGO/TTGO_TWatch_Library/tree/9884d62113cd2f7aa77cd179c346b9017eb08301).
- Outfit y Noto Emoji proceden de Google Fonts, con licencias SIL OFL en `assets`. Las fuentes generadas en C están incluidas para compilar sin regenerarlas.
- `boards/LilyGoWatch-S3.json` y `include/TWatchDisplay.h` proceden de LILYGO. Licencia MIT conservada en `assets/LILYGO-LICENSE.txt`.
