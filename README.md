# Atenuador de luz pesebre

ESP32-S3 + Shelly Dimmer 2 (Gen1), via Wi-Fi local. Sin router, Internet ni cables GPIO entre equipos. Ambos dispositivos necesitan su propia alimentacion adecuada.

## Secuencia

Al arrancar, se ordena el 100% con una transicion inicial de 1 s. Despues: 100% a 1% en 60 s (12 tramos de 5 s) y 1% a 100% en 40 s (8 tramos de 5 s). Repite continuamente. Los tiempos son nominales; la latencia Wi-Fi y el comportamiento real de las lamparas pueden introducir desviaciones. Ante un fallo de comunicacion, reintenta y reinicia el ciclo al 100%. No hay garantia de apagado si el ESP32 pierde conexion: el Shelly puede mantener su ultimo nivel.

## Instalacion

1. En el Wi-Fi del Shelly, abre http://192.168.33.1. Desactiva Timer > Auto OFF y Auto ON, Night mode y cualquier horario que interfiera. Comprueba que su punto de acceso sigue habilitado. Prueba manualmente el 1% y 100% con focos regulables. Si parpadean, sube el minimo en el Shelly y en config.h. No manipules el cableado de 230 V bajo tension.
2. En Arduino IDE 2, instala el paquete de placas esp32 de Espressif Systems. Selecciona ESP32S3 Dev Module (o tu placa exacta) y el puerto USB. Si procede, activa USB CDC On Boot para ver el monitor serie por USB nativo.
3. Abre AtenuadorPesebre/AtenuadorPesebre.ino. Por defecto busca un unico punto de acceso cuyo SSID comienza por shellydimmer. Si hay varios, escribe el nombre exacto en config.h. Si el AP o HTTP tiene contrasena, configura las credenciales localmente. No publiques tus contrasenas en GitHub.
4. Compila, carga y abre Monitor Serie a 115200. Verifica WiFi conectado y respuestas HTTP 200. No se necesitan bibliotecas externas al paquete ESP32.
5. Mide un ciclo completo: minimo a los 60 s y maximo a los 100 s desde el inicio de la primera bajada. Comprueba visualmente que no hay saltos ni parpadeos. Para detener la automatizacion, desconecta la alimentacion del ESP32 y apaga el Shelly desde su interfaz o un mando adecuado.

## API

https://shelly-api-docs.shelly.cloud/gen1/#shelly-dimmer-1-2-light-0

GET /light/0?brightness=50&transition=5000

## Estado

Version inicial: logica revisada, pendiente de compilar con el core ESP32 y validar fisicamente con los focos del usuario.
