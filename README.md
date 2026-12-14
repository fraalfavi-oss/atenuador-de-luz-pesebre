# Atenuador de luz pesebre — V3.7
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
4. Deten el ciclo y pulsa Guardar Shelly sin temporizadores si corresponde. Desactiva modo nocturno. Inicia y guarda el ciclo 100-1% en 60 s y vuelta en 40 s. Valida el minimo real de las lamparas. La fase neutra se configura con intensidad (0% al maximo seleccionado) y tiempo (0 a 3600 s): tras bajar al minimo, se ajusta al neutro en 1 s si difiere, se mantiene y sube desde esa intensidad hasta el maximo. Con 0 s conserva el ciclo anterior; al recuperar conexion durante el neutro se reinicia su espera. Los ajustes se guardan en NVS.
5. La clave queda en el firmware y el ciclo sobrevive al reinicio sin borrado de NVS. El ciclo automatico se recupera tras una perdida de comunicacion si estaba activado. El control manual o Detener desactiva el ciclo. No requiere Internet, router ni GPIO entre equipos. No conectes el ESP32 a 230 V.
## V3.6 — Rampas suaves
Bajada y subida usan una rampa lineal de alta resolucion: cada punto porcentual disponible cuando la duracion lo permite, con un intervalo nominal minimo de 100 ms y maximo de 5000 ms. Se omiten objetivos repetidos cuando el Shelly confirma el mismo nivel. Para 100 a 1% en 60 s se usan 99 objetivos (aprox. 606 ms entre ordenes), y para 1 a 100% en 40 s se usan 99 objetivos (aprox. 404 ms). Sin solape intencional ni curva visual. Se conservan el neutro, los parametros guardados y todo el codigo Wi-Fi. La API solo documenta niveles enteros 1 a 100; no se garantiza suavidad optica perfecta. La latencia HTTP y la respuesta de las lamparas afectan los tiempos y la suavidad. Si el neutro coincide con el maximo, la subida mantiene ese nivel.
## V3.7 — Apagado total
Minimo y neutro admiten 0%. El objetivo 0 envia turn=off con la transicion correspondiente, nunca brightness=0. Al regresar a un objetivo positivo se solicita turn=on si la salida esta apagada. La reconexion distingue OFF del ultimo brillo positivo recordado por el Shelly. Los valores anteriores, el control manual, la red y el algoritmo de rampas V3.6 se conservan. Para oscuridad total durante el neutro, configurar minimo y neutro en 0% y una duracion neutra positiva. La respuesta optica de 1% a OFF y viceversa depende de las lamparas.
## Limitaciones
La red privada protege el acceso Wi-Fi pero los clientes admitidos pueden controlar el dispositivo por HTTP. La recuperacion depende de que el Shelly vuelva a asociarse como cliente. No se garantiza ausencia de caidas, ni apagado si falla la comunicacion. Los tiempos de las rampas son nominales. V3.7 pendiente de compilacion y pruebas fisicas de WPA2, DHCP, reconexion y reinicio.
