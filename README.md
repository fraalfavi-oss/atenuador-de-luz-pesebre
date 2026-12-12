# Atenuador de luz pesebre — V3.0
ESP32-S3 + Shelly Dimmer 2. Plataforma existente esp32s3.
## Carga
En la raiz del proyecto, terminal PowerShell:
```powershell
git pull --ff-only origin main
py -m platformio run -e esp32s3 -t upload --upload-port COM7
py -m platformio device monitor -p COM7 -b 115200
```
## Configuracion unica
1. El ESP32 crea PESEBRE, canal 6, WPA2, con una clave aleatoria de 16 caracteres guardada en NVS. Lee la clave en el monitor serie USB (se repite cada 15 s). No se publica en GitHub ni en la web. No borres la flash si quieres conservarla.
2. Actualiza el Shelly conectado a Internet antes de migrar si es necesario. Desde su configuracion Wi-Fi cliente, selecciona PESEBRE e introduce la clave; DHCP automatico, sin IP estatica. Guarda. Cloud opcional durante la migracion; no se necesita para el funcionamiento local. La app oficial puede quedar sin conexion al pasar a la red sin Internet.
3. Conecta el movil a PESEBRE y abre http://192.168.4.1. El firmware localiza el Shelly conocido (MAC de la unidad CC7B5C520F34) mediante la lista de clientes y sus IP DHCP, y verifica /shelly. Si cambia la unidad se debe actualizar el identificador en el codigo.
4. Deten el ciclo y pulsa Guardar Shelly sin temporizadores si corresponde. Desactiva modo nocturno. Inicia y guarda el ciclo 100-1% en 60 s y vuelta en 40 s. Valida el minimo real de las lamparas.
5. Ciclo y clave sobreviven al reinicio sin borrado de NVS. El ciclo automatico se recupera tras una perdida de comunicacion si estaba activado. El control manual o Detener desactiva el ciclo. No requiere Internet, router ni GPIO entre equipos. No conectes el ESP32 a 230 V.
## Limitaciones
La red privada protege el acceso Wi-Fi pero los clientes admitidos pueden controlar el dispositivo por HTTP. La recuperacion depende de que el Shelly vuelva a asociarse como cliente. No se garantiza ausencia de caidas, ni apagado si falla la comunicacion. Los tiempos de las rampas son nominales. V3.0 pendiente de compilacion y pruebas fisicas de WPA2, DHCP, reconexion y reinicio.
