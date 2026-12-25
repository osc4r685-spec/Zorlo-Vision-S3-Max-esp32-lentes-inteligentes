# Lentes inteligentes con música propia, sin celular

Me regalaron unos lentes inteligentes **Zorlo Vision S3 Max**. Para casi todo dependían del celular y de su app, y yo no siempre puedo traer el celular. Así que les hice un "cerebro" de bolsillo con dos placas ESP32.

Ahora tocan mi música desde una microSD y cambio de canción tocando los lentes. **Sin celular, sin app, sin internet y sin soldar nada.**

## Qué hace

| En los lentes | Acción |
|---|---|
| 1 toque | Pausa o sigue |
| 2 toques rápidos | Siguiente canción |
| 3 toques rápidos | Canción anterior |
| Control de volumen | Volumen, como siempre |

Los lentes no se modifican ni se abren: funcionan como audífonos Bluetooth.

## Cómo funciona

```
microSD -> Freenove ESP32-S3 -> cables -> ESP32 WROOM-32 -> Bluetooth -> lentes
                ^                               |
                +------ toques de los lentes ---+
```

Uso dos placas porque cada una hace algo que la otra no:

- **ESP32-S3 (Freenove):** tiene ranura microSD y lee los MP3, pero no tiene Bluetooth clásico, el que usan los audífonos.
- **ESP32 WROOM-32:** sí tiene Bluetooth clásico, así que manda el audio a los lentes y recibe los toques.

## Material

- Freenove ESP32-S3 WROOM con ranura microSD
- ESP32 WROOM-32 con los pines ya puestos
- microSD con archivos MP3 (yo usé una de 1 GB)
- 5 cables Dupont
- Batería portátil USB

## Conexiones

Conecta los cables con las dos placas apagadas.

| Freenove S3 | WROOM-32 | Para qué |
|---|---|---|
| 41 | 26 | Reloj del audio (BCLK) |
| 42 | 25 | Canal (WS) |
| 1 | 27 | Audio (DATA) |
| 21 | 33 | Toques de los lentes |
| GND | GND | Tierra |

Cada placa se alimenta con su propio USB. No unas los pines de 5V ni de 3V3 entre ellas.

## Instalación

1. Instala **Arduino IDE** y el paquete de placas **esp32 de Espressif**. Usé la versión **3.3.13**.
2. Instala la librería [ESP32-A2DP](https://github.com/pschatzmann/ESP32-A2DP). Usé la 1.8.12.
3. En `lentes_receptor.ino`, cambia el nombre por el que muestran tus lentes o audífonos en Bluetooth:

   ```cpp
   const char* LENTES = "Zorlo Vision S3 Max";
   ```

4. Sube cada programa a su placa:

   | Programa | Placa en Arduino |
   |---|---|
   | `lentes_receptor` | ESP32 Dev Module |
   | `freenove_musica` | ESP32S3 Dev Module |

5. Copia tus MP3 a la microSD y métela en la Freenove.
6. Enciende las placas y pon los lentes en modo de emparejamiento.

## Problemas que tuve y cómo se resolvieron

- **`"C:\Users\..." no se reconoce como un comando`:** el paquete esp32 4.0.0 fallaba porque mi carpeta de usuario tiene un espacio. Con la 3.3.13 compiló.
- **La PC no veía el WROOM:** faltaba el driver CP210x de Silicon Labs.
- **La PC no veía la Freenove:** apareció al usar el puerto USB-OTG y entrar en modo de carga (mantener BOOT, presionar EN y soltar BOOT).
- **Conectaba, pero no se oía nada:** el volumen estaba en 30 de 127, que en esa librería es casi silencio.
- **Las flechas de los lentes no cambiaban de canción:** solo controlan el volumen. Por eso usé 1, 2 y 3 toques.

## Avisos con sonido

| Lo que se oye | Qué significa |
|---|---|
| Tres notas que suben | La Freenove arrancó |
| Un bip grave cada 3 segundos | No lee la microSD |
| Dos bips graves cada 3 segundos | No encontró MP3 |

## Limitaciones

- Hay que emparejar los lentes cada vez que se encienden las placas.
- Las placas tienen que estar cerca de los lentes.
- No usa la cámara ni la IA de los lentes.
- Solo lo he probado con mis lentes. Otros audífonos Bluetooth podrían funcionar, pero sus toques pueden mandar señales distintas.

## Ideas para después

- Conexión automática sin emparejar
- Radio por internet
- Asistente de IA por voz
- Usar la cámara de la Freenove

## Créditos

- [ESP32-A2DP](https://github.com/pschatzmann/ESP32-A2DP), de Phil Schatzmann
- [minimp3](https://github.com/lieff/minimp3), de lieff (CC0), incluido en este repositorio
- El código se escribió con ayuda de Claude, de Anthropic. Yo armé, conecté y probé todo.

Este proyecto no tiene relación con Zorlo, Freenove ni Espressif. No incluye música.

## Licencia

MIT. Consulta el archivo `LICENSE`.
