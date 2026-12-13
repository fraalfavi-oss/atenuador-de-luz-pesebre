# Atenuador de luz pesebre — V3.5
ESP32-S3 + Shelly Dimmer 2. Plataforma existente esp32s3.
## Carga
En la raiz del proyecto, terminal PowerShell:
```powershell
git pull --ff-only origin main
py -m platformio run -e esp32s3 -t upload --upload-port COM7
py -m platformio device monitor -p COM7 -b 115200
```
## Configuracion unica
1. El ESP32 crea PESEBRE, canal 6, WPA2, con la clave fija incluida en el firmware por solicitud del propietario. No requiere archivos locales. La clave es publica y facil de adivinar; no reutilizarla en otras redes ni considerar esta red una barrera de seguridad frente a terceros.
2. Actualiza el Shelly conectado a Internet antes de migrar si es necesario. Desde su configuracion Wi-Fi cliente, selecciona PESEBRE e introduce la clave; DHCP automatico, sin IP estatica. Guarda. Cloud opcional durante la migracion; no se necesita para el funcionamiento local. La app oficial puede quedar sin conexion al pasar a la red sin Internet.
3. Conecta el movil a PESEBRE y abre http://192.168.4.1. El firmware localiza el Shelly conocido (MAC de la unidad CC7B5C520F34) mediante la lista de clientes y sus IP DHCP, y verifica /shelly. Si cambia la unidad se debe actualizar el identificador en el codigo.
4. Deten el ciclo y pulsa Guardar Shelly sin temporizadores si corresponde. Desactiva modo nocturno. Inicia y guarda el ciclo 100-1% en 60 s y vuelta en 40 s. Valida el minimo real de las lamparas. La fase neutra se configura con intensidad (1% al maximo seleccionado) y tiempo (0 a 3600 s): tras bajar al minimo, se ajusta al neutro en 1 s si difiere, se mantiene y sube desde esa intensidad hasta el maximo. Con 0 s conserva el ciclo anterior; al recuperar conexion durante el neutro se reinicia su espera. Los ajustes se guardan en NVS.
5. La clave queda en el firmware y el ciclo sobrevive al reinicio sin borrado de NVS. El ciclo automatico se recupera tras una perdida de comunicacion si estaba activado. El control manual o Detener desactiva el ciclo. No requiere Internet, router ni GPIO entre equipos. No conectes el ESP32 a 230 V.
## Rampas suaves (desde V3.4)
Bajada y subida usan segmentos lineales de hasta 5000 ms, con interpolacion interna del Shelly y sin solape intencional de comandos. Por ejemplo, 60 s requieren 12 ordenes, 40 s requieren 8. Se conservan el neutro, las configuraciones guardadas y todo el codigo Wi-Fi. El brillo de la API tiene resolucion entera; la suavidad optica depende del firmware y las lamparas. Los tiempos son nominales.
## V3.5 — Curva visual ajustable
El objetivo de brillo sigue la funcion minimo + (maximo-minimo) * x^gamma; x es la fraccion ascendente del tiempo o su inversa en bajada. El ajuste se guarda en NVS; por defecto 2.0 (si no existia). 1.0 restaura la curva lineal anterior, 0.5/0.7 son curvas inversas; 1.5 a 4.0 dan mayor tiempo en la zona baja. La compensacion es empirica, no una calibracion fotometrica. Los objetivos son porcentajes enteros y se conservan los segmentos nativos de hasta 5 s, extremos, neutro, duraciones y codigo Wi-Fi. Si no mejora, seleccionar 1.0. Tras reconexion se busca el ultimo objetivo de la curva alcanzado en la direccion de la rampa.
## Limitaciones
La red privada protege el acceso Wi-Fi pero los clientes admitidos pueden controlar el dispositivo por HTTP. La recuperacion depende de que el Shelly vuelva a asociarse como cliente. No se garantiza ausencia de caidas, ni apagado si falla la comunicacion. Los tiempos de las rampas son nominales. V3.5 pendiente de compilacion y pruebas fisicas de WPA2, DHCP, reconexion y reinicio.
