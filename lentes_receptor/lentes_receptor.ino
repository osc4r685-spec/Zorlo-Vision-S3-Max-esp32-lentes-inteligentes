// PLACA 2: ESP32 WROOM. Recibe el audio por cable y lo manda a los lentes por Bluetooth.
// Cables desde la Freenove: 41 -> 26, 42 -> 25, 1 -> 27, GND -> GND
// Cable de los botones: 33 -> 21 de la Freenove
// Dejar presionado BOOT = cambia el volumen.
#include "BluetoothA2DPSource.h"
#include <driver/i2s_std.h>
#include <freertos/stream_buffer.h>

const char* LENTES = "Zorlo Vision S3 Max";
const int VOLUMEN_INICIAL = 60;  // de 0 a 127
const int PIN_RELOJ = 26, PIN_CANAL = 25, PIN_DATOS = 27;
const int FOCO = 2;
const int BOTON = 0;
const int PIN_ORDENES = 33;

BluetoothA2DPSource bt;
A2DPNoVolumeControl sinReduccion;
i2s_chan_handle_t entrada;
StreamBufferHandle_t reserva;
const size_t RESERVA = 24 * 1024;
volatile uint32_t recibidos = 0;
volatile uint32_t enviados = 0;

// Lee sin parar lo que manda la Freenove y lo guarda en la reserva
void leerCable(void*) {
  static uint8_t bloque[1024];
  while (true) {
    size_t n = 0;
    i2s_channel_read(entrada, bloque, sizeof(bloque), &n, 200);
    if (n == 0) continue;
    recibidos = recibidos + n;
    if (xStreamBufferSpacesAvailable(reserva) >= n) xStreamBufferSend(reserva, bloque, n, 0);
  }
}

int32_t audio(Frame* f, int32_t n) {
  static bool lleno = false;
  size_t pedido = n * sizeof(Frame);
  size_t hay = xStreamBufferBytesAvailable(reserva);
  if (!lleno && hay >= RESERVA / 2) lleno = true;
  if (lleno && hay < pedido) lleno = false;
  if (lleno) {
    xStreamBufferReceive(reserva, f, pedido, 0);
  } else {
    memset((void*)f, 0, pedido);
  }
  enviados = enviados + n;
  delay(1);
  return n;
}

// Toques en los lentes: 1 = pausa / seguir, 2 rapidos = siguiente, 3 rapidos = anterior
const uint32_t ESPERA_TOQUES = 700;  // tiempo maximo entre toques, en milisegundos
volatile int toques = 0;
volatile uint32_t ultimoToque = 0;

void botonLentes(uint8_t tecla, bool suelto) {
  Serial.printf("Lentes: tecla 0x%02X %s\n", tecla, suelto ? "suelta" : "presionada");
  if (suelto) return;
  if (tecla == ESP_AVRC_PT_CMD_FORWARD) Serial2.print("#N");
  if (tecla == ESP_AVRC_PT_CMD_BACKWARD) Serial2.print("#A");
  if (tecla == ESP_AVRC_PT_CMD_PLAY || tecla == ESP_AVRC_PT_CMD_PAUSE || tecla == ESP_AVRC_PT_CMD_STOP) {
    if (millis() - ultimoToque < 60) return;
    ultimoToque = millis();
    toques = toques + 1;
  }
}

void revisarToques() {
  if (toques > 0 && millis() - ultimoToque > ESPERA_TOQUES) {
    int n = toques;
    toques = 0;
    Serial.printf("Toques: %d\n", n);
    if (n == 1) Serial2.print("#P");
    if (n == 2) Serial2.print("#N");
    if (n >= 3) Serial2.print("#A");
  }
  static int volumen = -1;
  if (bt.get_volume() != volumen) {
    volumen = bt.get_volume();
    Serial.printf("Volumen de los lentes: %d\n", volumen);
  }
}

bool encontrado(const char* nombre, esp_bd_addr_t dir, int rssi) {
  Serial.print("Encontrado: ");
  Serial.println(nombre);
  return strcmp(nombre, LENTES) == 0;
}

void revisarBoton() {
  static uint32_t desde = 0;
  static bool antes = false, listo = false;
  bool ahora = digitalRead(BOTON) == LOW;
  if (ahora && !antes) {
    desde = millis();
    listo = false;
  }
  if (ahora && !listo && millis() - desde > 800) {
    listo = true;
    int v = bt.get_volume() + 15;
    if (v > 105) v = 30;
    bt.set_volume(v);
    Serial.printf("Volumen: %d\n", v);
  }
  antes = ahora;
}

void revisarConexion() {
  static uint32_t antesEnv = 0, antesRec = 0;
  static int segundos = 0, mudo = 0;
  bool cable = recibidos != antesRec;
  bool sale = enviados != antesEnv;
  antesRec = recibidos;
  antesEnv = enviados;
  if (!bt.is_connected()) {
    segundos = mudo = 0;
    digitalWrite(FOCO, LOW);
    Serial.println(cable ? "Buscando lentes... | cable: SI llega" : "Buscando lentes... | cable: NO llega");
    return;
  }
  segundos++;
  if (segundos == 2) bt.set_volume(VOLUMEN_INICIAL);
  digitalWrite(FOCO, sale && cable ? HIGH : LOW);
  if (segundos % 5 == 0) {
    Serial.printf("Conectado | cable: %s | Bluetooth: %s\n", cable ? "SI llega" : "NO llega", sale ? "SI sale" : "NO sale");
  }
  mudo = sale ? 0 : mudo + 1;
  if (mudo >= 15) {
    Serial.println("Reintentando audio...");
    esp_a2d_media_ctrl(ESP_A2D_MEDIA_CTRL_START);
    mudo = 0;
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("RECEPTOR 3");
  Serial2.begin(9600, SERIAL_8N1, -1, PIN_ORDENES);
  pinMode(FOCO, OUTPUT);
  pinMode(BOTON, INPUT_PULLUP);
  reserva = xStreamBufferCreate(RESERVA, 1);

  i2s_chan_config_t canal = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
  canal.dma_desc_num = 6;
  canal.dma_frame_num = 256;
  ESP_ERROR_CHECK(i2s_new_channel(&canal, NULL, &entrada));
  i2s_std_config_t cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)PIN_RELOJ,
      .ws = (gpio_num_t)PIN_CANAL,
      .dout = I2S_GPIO_UNUSED,
      .din = (gpio_num_t)PIN_DATOS,
      .invert_flags = {false, false, false},
    },
  };
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(entrada, &cfg));
  ESP_ERROR_CHECK(i2s_channel_enable(entrada));
  xTaskCreatePinnedToCore(leerCable, "cable", 4096, NULL, 10, NULL, 1);

  bt.set_volume_control(&sinReduccion);
  bt.set_ssid_callback(encontrado);
  bt.set_data_callback_in_frames(audio);
  bt.set_avrc_passthru_command_callback(botonLentes);
  bt.start();
}

void loop() {
  static uint32_t ultimo = 0;
  revisarBoton();
  revisarToques();
  if (millis() - ultimo >= 1000) {
    ultimo = millis();
    revisarConexion();
  }
  delay(10);
}
