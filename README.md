# Atenuador de luz pesebre — v2.3 local sin contraseña

ESP32-S3 + Shelly Dimmer 2 (Gen1). Firmware PlatformIO en src/. El sketch AtenuadorPesebre/ se conserva como version anterior; no se usa en PlatformIO.

## Carga desde VS Code (Windows)

Instala la extension PlatformIO y abre su terminal (PIO Home / Core CLI). En la raiz del proyecto:
```powershell
py -m platformio device list
py -m platformio run
py -m platformio run -t upload --upload-port COM7
py -m platformio device monitor -p COM7 -b 115200
```
Sustituye COM7 por el puerto real. Si pio no esta en PATH, usa la terminal PlatformIO o & "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" seguido de los argumentos. Usa el puerto USB nativo para el monitor CDC; el programa vuelve a imprimir los datos del AP cada 15 s. Si no entra en modo carga, mantén BOOT, pulsa RESET, suelta BOOT y vuelve a detectar el puerto. La configuracion usa ESP32-S3 de 16 MB; no requiere PSRAM.

## Emparejamiento y control

1. Alimenta el Shelly instalado correctamente y habilita su propio AP Wi-Fi. Desactiva Auto OFF, Auto ON, Night mode y horarios que interfieran. Verifica que las lamparas son regulables.
2. En el monitor serie veras la red Pesebre-XXXX (red abierta, sin contraseña). Conecta el movil o PC a esa red; acepta mantener la conexion aunque no tenga Internet.
3. Abre http://192.168.4.1. Pulsa Buscar redes Shelly y selecciona su SSID, o escribelo exactamente. El Shelly debe tener AP abierto y autenticacion HTTP desactivada. Pulsa Emparejar y guardar.
4. Si el telefono pierde momentaneamente el AP mientras cambia el canal de radio, vuelve a conectar a Pesebre-XXXX. El ESP32 conserva la configuracion. Espera al estado Shelly conectado (respuesta HTTP valida, no solo Wi-Fi).
5. Prueba el deslizador y los botones Encender/Apagar. El control manual desactiva el ciclo. Ajusta el minimo si hay parpadeos o apagado a intensidad baja.
6. Inicia el ciclo: maximo 100%, minimo 1%, bajada 60 s, subida 40 s. El ciclo y los parametros quedan guardados en NVS y se reanudan tras reinicio o recuperacion de la conexion. Detener ciclo permite terminar la transicion actual; Apagar solicita apagar y desactiva el ciclo.

## Arquitectura

ESP32 funciona como AP local (192.168.4.1) y cliente del AP Shelly (192.168.33.1). No requiere router ni Internet ni conexion de GPIO entre dispositivos. No conectes terminales de red de 230 V al ESP32. La pagina se sirve desde flash y el ciclo se ejecuta en firmware aunque cierres el navegador. Ambas redes quedan abiertas, sin autenticacion. Cualquier persona al alcance Wi-Fi puede controlar la luz: usar solo donde sea aceptable ese riesgo. Las claves antiguas se eliminan de NVS al arrancar.

La API Gen1 admite transiciones de hasta 5000 ms: https://shelly-api-docs.shelly.cloud/gen1/#shelly-dimmer-1-2-light-0. El ciclo por defecto usa 99 pasos de 1 punto porcentual por rampa (606 ms en bajada y 404 ms en subida, aproximadamente). Para duraciones muy cortas se agrupan pasos y para duraciones largas se respetan los 5 s maximos de transicion. Los tiempos son nominales y dependen de la latencia y del dimmer. Al recuperar conexion, se retoma la direccion desde el nivel informado por el Shelly, si es valido y sigue encendido. Tras reinicio completo se empieza desde el maximo. Si falla la red, no se puede garantizar el apagado: el Shelly puede mantener su ultimo nivel. Manualmente puedes usar su control propio.

No es posible garantizar Wi-Fi sin ninguna interrupcion. AP y STA comparten radio y canal; el AP del ESP32 puede desconectar temporalmente clientes durante un cambio de canal o escaneo. Los reintentos son automaticos. No escanea redes mientras existe conexion activa.

## Estado

Archivos publicados. Pendiente de compilacion en PlatformIO y pruebas fisicas: emparejamiento, 1%, ciclo 100 s, reconexion y reinicio.

## Modo de red estable opcional

El modo original sigue siendo el predeterminado. Para evitar cambios de canal y escaneos del ESP32, se puede invertir la topologia: ESP32 solo AP, Shelly cliente. No cambia el firmware del Shelly.

1. Anota el SSID exacto Pesebre-XXXX. Desde la interfaz original del Shelly, Internet & Security > Wi-Fi Mode Client, configura esa red abierta, con IP estatica 192.168.4.200, mascara 255.255.255.0 y gateway 192.168.4.1; desactiva cloud y roaming. No cambies cableado. Al activar STA, Gen1 puede desactivar su propio AP: comprueba primero que puedes acceder a http://192.168.4.200 conectado a Pesebre-XXXX. Si no, consulta la recuperacion oficial del dispositivo; no hagas un reset a ciegas.
2. En la web del ESP32 abre Modo de red estable y activa modo red Pesebre. El ESP32 reinicia en modo AP y se comunica con 192.168.4.200. Reconecta el movil y comprueba estado Shelly conectado. Inicia de nuevo el ciclo.
3. Para volver al modo original, es necesario volver a habilitar el AP del Shelly y elegir modo original en la interfaz del ESP32. No se garantiza continuidad ante caidas de alimentacion o interferencias.

Version 2.2 publicada, sin compilacion ni validacion fisica todavia.

## V2.3 — Suavidad y diagnostico

Las rampas usan una mezcla 50% lineal y 50% smoothstep, calculando el tiempo de cada incremento entero. La velocidad cambia suavemente cerca de ambos extremos; se mantiene la duracion nominal configurada. Se aplica un solape de hasta 40 ms en transiciones interiores, sin exceder 5000 ms, y se evita en los extremos. La API solo acepta porcentajes enteros; no hay garantia de suavidad optica con cualquier lampara. Los intervalos medios siguen siendo 606/404 ms pero son variables. La interfaz incluye tiempo activo del ESP32, errores HTTP y caidas STA; observar esos datos tras una interrupcion. Las desconexiones HTTP aisladas no provocan inmediatamente un reinicio de la asociacion. El boton Guardar Shelly sin temporizadores, con el ciclo detenido y confirmacion explicita, configura y verifica Auto ON/OFF a 0 y horarios desactivados directamente en la memoria del Shelly. No instala el ciclo en el Shelly. Comprobar Night Mode aparte. El modo AP unico sigue siendo opcional y debe configurarse manualmente en el Shelly. Pendiente de compilar y validar fisicamente.
