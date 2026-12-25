// PLACA 1: Freenove ESP32-S3. Lee los MP3 de la microSD y los manda por cable.
// Cables hacia el ESP32 WROOM: 41 -> 26, 42 -> 25, 1 -> 27, GND -> GND
// Cable de los botones: 21 <- 33 del WROOM
// Boton BOOT: toque corto = siguiente cancion. Dejarlo presionado = pausa / seguir.
#include <FS.h>
#include <SD_MMC.h>
#include <vector>
#include <algorithm>
#include <driver/gpio.h>
#include <driver/i2s_std.h>
extern "C" {
#include "src/minimp3.h"
}

const int PIN_RELOJ = 41, PIN_CANAL = 42, PIN_DATOS = 1;
const int SD_CLK = 39, SD_CMD = 38, SD_D0 = 40;
const int BOTON = 0;
const int PIN_ORDENES = 21;

i2s_chan_handle_t salida;
std::vector<String> canciones;
volatile int salto = 0;  // 1 = siguiente, -1 = anterior
volatile bool pausa = false;

const int TAM = 16 * 1024;
static uint8_t datos[TAM];
static mp3d_sample_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
static mp3dec_t mp3;

// Junta el audio y lo manda, siempre en estereo a 44100 Hz
void mandar(int16_t izq, int16_t der) {
  static int16_t bloque[512];
  static int n = 0;
  bloque[n++] = izq;
  bloque[n++] = der;
  if (n == 512) {
    size_t escritos;
    i2s_channel_write(salida, bloque, sizeof(bloque), &escritos, portMAX_DELAY);
    n = 0;
  }
}

void bip(float hz, int ms) {
  int total = 441 * ms / 10;
  for (int i = 0; i < total; i++) {
    int16_t v = hz > 0 ? 6000 * sinf(2 * PI * hz * i / 44100.0f) : 0;
    mandar(v, v);
  }
}

void buscarCanciones(File carpeta, int nivel) {
  while (File f = carpeta.openNextFile()) {
    String ruta = f.path();
    String nombre = f.name();
    if (f.isDirectory()) {
      if (nivel < 4 && !nombre.startsWith(".")) buscarCanciones(f, nivel + 1);
    } else {
      String fin = nombre;
      fin.toLowerCase();
      if (fin.endsWith(".mp3") && !nombre.startsWith(".")) canciones.push_back(ruta);
    }
    f.close();
  }
}

// Se salta la caratula y los datos del inicio del MP3
void saltarEtiqueta(File& f) {
  uint8_t h[10];
  if (f.read(h, 10) == 10 && h[0] == 'I' && h[1] == 'D' && h[2] == '3') {
    uint32_t t = ((h[6] & 127) << 21) | ((h[7] & 127) << 14) | ((h[8] & 127) << 7) | (h[9] & 127);
    f.seek(t + 10);
  } else {
    f.seek(0);
  }
}

bool tocar(const String& ruta) {
  File f = SD_MMC.open(ruta);
  if (!f) return false;
  Serial.println("Tocando: " + ruta);
  saltarEtiqueta(f);
  mp3dec_init(&mp3);
  int hay = 0;
  bool fin = false, sono = false;
  uint32_t fase = 0;
  int32_t li = 0, ld = 0;

  while (salto == 0) {
    if (pausa) {
      mandar(0, 0);
      continue;
    }
    if (!fin && hay < TAM / 2) {
      int r = f.read(datos + hay, TAM - hay);
      if (r <= 0) fin = true;
      else hay += r;
    }
    mp3dec_frame_info_t info;
    int n = mp3dec_decode_frame(&mp3, datos, hay, pcm, &info);
    if (info.frame_bytes == 0) {
      if (fin) break;
      if (hay >= TAM / 2) hay = 0;
      continue;
    }
    hay -= info.frame_bytes;
    memmove(datos, datos + info.frame_bytes, hay);

    for (int i = 0; i < n; i++) {
      int32_t izq = pcm[i * info.channels];
      int32_t der = info.channels == 2 ? pcm[i * 2 + 1] : izq;
      if (info.hz == 44100) {
        mandar(izq, der);
      } else {
        while (fase < 44100) {
          int32_t p = fase * 1024 / 44100;
          mandar(li + (izq - li) * p / 1024, ld + (der - ld) * p / 1024);
          fase += info.hz;
        }
        fase -= 44100;
        li = izq;
        ld = der;
      }
      sono = true;
    }
  }
  f.close();
  return sono;
}

void musica(void*) {
  bip(523, 150);
  bip(659, 150);
  bip(784, 250);
  bip(0, 500);

  SD_MMC.setPins(SD_CLK, SD_CMD, SD_D0);
  while (!SD_MMC.begin("/sdcard", true)) {
    Serial.println("No leo la microSD. Revisa que este bien metida.");
    bip(300, 200);
    bip(0, 2800);
  }
  File raiz = SD_MMC.open("/");
  buscarCanciones(raiz, 0);
  raiz.close();
  std::sort(canciones.begin(), canciones.end());
  Serial.printf("Canciones encontradas: %d\n", (int)canciones.size());

  int actual = 0, sentido = 1, fallas = 0;
  while (true) {
    int total = canciones.size();
    bool sono = total > 0 && tocar(canciones[actual]);
    int mover = salto;
    salto = 0;
    if (mover != 0) sentido = mover;
    else if (sono) sentido = 1;
    if (sono || mover != 0) fallas = 0;
    else fallas++;
    if (total > 0) actual = (actual + sentido + total) % total;
    if (fallas >= total) {
      fallas = 0;
      Serial.println("No hay MP3 que pueda tocar en la microSD.");
      bip(300, 200);
      bip(300, 200);
      bip(0, 2600);
    }
  }
}

// Ordenes que llegan de los lentes: #N siguiente, #A anterior, #P pausa
void revisarLentes() {
  static char previo = 0;
  while (Serial1.available()) {
    char c = Serial1.read();
    if (previo == '#') {
      if (c == 'N') {
        pausa = false;
        salto = 1;
      }
      if (c == 'A') {
        pausa = false;
        salto = -1;
      }
      if (c == 'P') pausa = !pausa;
      Serial.printf("Boton de los lentes: %c\n", c);
    }
    previo = c;
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("FREENOVE MUSICA 2");
  pinMode(BOTON, INPUT_PULLUP);
  Serial1.begin(9600, SERIAL_8N1, PIN_ORDENES, -1);
  gpio_set_pull_mode((gpio_num_t)PIN_ORDENES, GPIO_PULLUP_ONLY);

  i2s_chan_config_t canal = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  canal.dma_desc_num = 8;
  canal.dma_frame_num = 512;
  canal.auto_clear = true;
  ESP_ERROR_CHECK(i2s_new_channel(&canal, &salida, NULL));
  i2s_std_config_t cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)PIN_RELOJ,
      .ws = (gpio_num_t)PIN_CANAL,
      .dout = (gpio_num_t)PIN_DATOS,
      .din = I2S_GPIO_UNUSED,
      .invert_flags = {false, false, false},
    },
  };
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(salida, &cfg));
  ESP_ERROR_CHECK(i2s_channel_enable(salida));

  xTaskCreatePinnedToCore(musica, "musica", 40 * 1024, NULL, 5, NULL, 0);
}

void loop() {
  static uint32_t desde = 0;
  static bool antes = false, largo = false;
  bool ahora = digitalRead(BOTON) == LOW;
  if (ahora && !antes) {
    desde = millis();
    largo = false;
  }
  if (ahora && !largo && millis() - desde > 800) {
    largo = true;
    pausa = !pausa;
    Serial.println(pausa ? "Pausa" : "Sigue");
  }
  if (!ahora && antes && !largo && millis() - desde > 40) salto = 1;
  antes = ahora;
  revisarLentes();
  delay(10);
}
