#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ESPAsyncWebServer.h>
#include <time.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <TM1637Display.h>

// Configuración WiFi
#define WIFI_SSID "Claro-Fibra 2218"
#define WIFI_PASSWORD "13022171"

const uint8_t SEG_HOLA [] = {
	SEG_B | SEG_C | SEG_E | SEG_F | SEG_G,           // H
	SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,   // O
	SEG_D | SEG_E | SEG_F,                           // L
	SEG_A | SEG_B | SEG_C | SEG_E | SEG_F | SEG_G    // A
};

// Configuración NTP
const char* ntpServer = "ar.pool.ntp.org";
const long gmtOffset_sec = -10800; // GMT-3 para Argentina
const int daylightOffset_sec = 0;

// Pines
#define BUTTON_PIN  10
#define BUZZER_PIN  2
#define RELAY_PIN   3
#define DS18B20_PIN 4
#define TM1637_CLK  1
#define TM1637_DIO  0
#define TENSION     20
#define TEMP_TE     70
#define TEMP_MATE   80
#define TEMP_CAFE   90
#define TEMP_HERVIR 100

// Temperaturas preestablecidas
enum TempMode {
  MODO_RELOJ,
  MODO_TE,      // 70°C
  MODO_CAFE,    // 90°C
  MODO_MATE,    // 80°C
  MODO_HERVIR   // 100°C
};

// Variables globales
TempMode ModoActual = MODO_RELOJ;
TempMode ModoElegido = MODO_TE;
bool Calentando = false;
float TempActual = 0.0;
int TempObjetivo = 0;
unsigned long UltimaPulsacion = 0;
bool BotonPresionado = false;
bool PulsacionLarga = false;
int animationStep = 0;
unsigned long UltimaAnimacion = 0;
struct tm timeinfo;
unsigned long UltimoParpadeo = 0;
bool Parpadeo = true;

// Objetos
OneWire oneWire (DS18B20_PIN);
DallasTemperature sensors (&oneWire);
TM1637Display display (TM1637_CLK, TM1637_DIO);
AsyncWebServer server (80);

// Notas musicales
#define NOTE_C5 523
#define NOTE_D5 587
#define NOTE_E5 659
#define NOTE_G5 784
#define NOTE_A5 880
#define NOTE_C6 1047

// Prototipos
void playStartupMelody ();
void playBeep ();
void playCompleteMelody ();
void actualizarDisplay ();
void showAnimation ();
void handleButton ();
void setupWebServer ();
String getModeName (TempMode mode);

void setup () {
  Serial.begin (115200);
  
  // Configurar pines
  pinMode (BUTTON_PIN, INPUT_PULLUP);
  pinMode (BUZZER_PIN, OUTPUT);
  pinMode (RELAY_PIN, OUTPUT);
  pinMode (TENSION, INPUT);
  digitalWrite (RELAY_PIN, LOW);
  
  // Inicializar Buzzer para evitar error ledc
  tone (BUZZER_PIN, 1000, 1);
  delay (1);
  noTone (BUZZER_PIN);
  
  // Inicializar display
  display.setBrightness (7);
  display.showNumberDec (0, false);
  
  // Inicializar sensor de temperatura
  sensors.begin ();
  
  // Conectar WiFi
  WiFi.begin (WIFI_SSID, WIFI_PASSWORD);
  display.setSegments (SEG_HOLA); // Mostrar durante conexión
  
  while (WiFi.status () != WL_CONNECTED) {
    delay (500);
    Serial.print (".");
  }
  
  Serial.println ("\nWiFi conectado");
  Serial.print ("IP: ");
  Serial.println (WiFi.localIP());
  
  // Configurar NTP
  configTime (gmtOffset_sec, daylightOffset_sec, ntpServer);
  
  // Sincronizacion horaria inicial
  if (getLocalTime (&timeinfo))
    playBeep ();

  // Configurar OTA
  ArduinoOTA.setHostname ("Pavatech");
  ArduinoOTA.begin ();
  
  // Configurar servidor web
  setupWebServer ();
  server.begin ();
  
  // Melodía de inicio
  playStartupMelody ();
}

void loop() {

  ArduinoOTA.handle ();
  handleButton ();
  
  // Leer temperatura cada 500ms
  static unsigned long lastTempRead = 0;
  if (millis () - lastTempRead > 500) {
    sensors.requestTemperatures ();
    TempActual = sensors.getTempCByIndex (0);
    lastTempRead = millis ();
  }
  
  // Control de calentamiento
  if (Calentando) {
    if (TempActual >= TempObjetivo) {
      digitalWrite (RELAY_PIN, LOW);
      Calentando = false;
      playCompleteMelody ();
      ModoActual = MODO_RELOJ;
    }
    // Mostrar animación mientras calienta
    //if (ModoActual != MODO_RELOJ && (millis () - UltimaAnimacion > 800)) {
      //showAnimation ();
      //UltimaAnimacion = millis();
    //}
  } else {
    // Actualizar display cada 200ms cuando no está calentando
    static unsigned long lastDisplayUpdate = 0;
    if (millis() - lastDisplayUpdate > 200) {
      actualizarDisplay();
      lastDisplayUpdate = millis();
    }
  }
  
  delay(10);
}

void handleButton() {
  bool estadoBoton = digitalRead(BUTTON_PIN);
  
  if (estadoBoton && !BotonPresionado) {
    // Botón presionado
    BotonPresionado = true;
    UltimaPulsacion = millis();
    PulsacionLarga = false;
  }
  
  if (BotonPresionado && estadoBoton) {
    // Detectar pulsación larga (> 1 segundo)
    if (!PulsacionLarga && (millis() - UltimaPulsacion > 1000)) {
      PulsacionLarga = true;
      // Pulsación larga: iniciar calentamiento
      playBeep ();
      delay (100);
      playBeep ();
      
      switch (ModoElegido) {
        case MODO_TE: TempObjetivo = TEMP_TE; break;
        case MODO_CAFE: TempObjetivo = TEMP_CAFE; break;
        case MODO_MATE: TempObjetivo = TEMP_MATE; break;
        case MODO_HERVIR: TempObjetivo = TEMP_HERVIR; break;
        default: TempObjetivo = TEMP_HERVIR;
      }
      Calentando = true;
      digitalWrite (RELAY_PIN, HIGH);
      animationStep = 0;
    }
  }
  
  if (!estadoBoton && BotonPresionado) {
    // Botón liberado
    if (!PulsacionLarga) {
      // Pulsación corta: cambiar modo
      playBeep();
      
      if (ModoActual == MODO_RELOJ) {
        ModoActual = MODO_TE;
        ModoElegido = MODO_TE;
      } else {
        switch(ModoElegido) {
          case MODO_TE: ModoElegido = MODO_MATE; break;
          case MODO_MATE: ModoElegido = MODO_CAFE; break;
          case MODO_CAFE: ModoElegido = MODO_HERVIR; break;
          case MODO_HERVIR: ModoElegido = MODO_TE; break;
        }
        ModoActual = ModoElegido;
      }
    }
    BotonPresionado = false;
  }
}

void actualizarDisplay () {
  
  unsigned long ahorita = millis ();
  if (ahorita - UltimoParpadeo >= 1000) {
    Parpadeo = !Parpadeo;
    UltimoParpadeo = ahorita;
  }
  
  if (ModoActual == MODO_RELOJ) {
    // Mostrar hora con parpadeo de los dos puntos cada segundo
    int horaActual = timeinfo.tm_hour * 100 + timeinfo.tm_min;
    uint8_t dosPuntos = Parpadeo ? 0b01000000 : 0;  // 0b01000000 = dos puntos encendidos
    display.showNumberDecEx (horaActual, dosPuntos, true); // true = rellenar con ceros a la izquierda
  }
  else {
    // Mostrar temperatura objetivo
    int temp = 0;
    switch(ModoActual) {
      case MODO_TE: temp = TEMP_TE; break;
      case MODO_CAFE: temp = TEMP_CAFE; break;
      case MODO_MATE: temp = TEMP_MATE; break;
      case MODO_HERVIR: temp = TEMP_HERVIR; break;
      default: temp = 0;
    }
    //display.showNumberDec(temp, false);
    uint8_t tempCelsius [] = {
      display.encodeDigit (temp / 10), // Decenas
      display.encodeDigit (temp % 10), // Unidades
      SEG_A | SEG_B | SEG_F | SEG_G,   // Símbolo de grados
      SEG_A | SEG_D | SEG_E | SEG_F    // Letra C
    };

    if (!Calentando)
      display.setSegments (tempCelsius);
    else
      if (Parpadeo)
        display.clear (); // apago el display
      else
        display.setSegments (tempCelsius);
  }
}

void showAnimation() {

  // Patrones de segmentos para la animación de rueda
  const uint8_t wheel_frames[] = {
    0b00000001, // A
    0b00000010, // B
    0b00000100, // C
    0b00001000, // D
    0b00010000, // E
    0b00100000, // F
    0b01000000  // G
  };
  const int num_frames = sizeof(wheel_frames) / sizeof(wheel_frames[0]);
  int current_frame_index = 0;
  unsigned long last_update_time = 0;
  const long update_interval = 100; // Intervalo en ms para cambiar el frame de la rueda
  
  unsigned long current_time = millis();
  
  // Lógica de avance de la rueda
  if (current_time - last_update_time >= update_interval) {
    current_frame_index = (current_frame_index + 1) % num_frames;
    last_update_time = current_time;
  }
  
  // Array de 4 bytes (patrones de segmentos para los 4 dígitos)
  uint8_t data[] = { 0, 0, 0, 0 }; 

  // 2. Aplicar el efecto de rueda en el dígito 0 (izquierda)
  data[0] = wheel_frames[current_frame_index];

  // Enviar el array de segmentos al display. 
  // La función showSegments recibe un array de 4 bytes y la posición inicial (0)
  display.setSegments(data, 4, 0);
}

void playStartupMelody() {
  tone(BUZZER_PIN, NOTE_C5, 150);
  delay(150);
  tone(BUZZER_PIN, NOTE_E5, 150);
  delay(150);
  tone(BUZZER_PIN, NOTE_G5, 150);
  delay(150);
  tone(BUZZER_PIN, NOTE_C6, 300);
  delay(300);
  noTone(BUZZER_PIN);
}

void playBeep() {
  tone(BUZZER_PIN, NOTE_A5, 100);
  delay(100);
  noTone(BUZZER_PIN);
}

void playCompleteMelody() {
  tone(BUZZER_PIN, NOTE_G5, 200);
  delay(200);
  tone(BUZZER_PIN, NOTE_C6, 200);
  delay(200);
  tone(BUZZER_PIN, NOTE_E5, 200);
  delay(200);
  tone(BUZZER_PIN, NOTE_G5, 400);
  delay(400);
  noTone(BUZZER_PIN);
}

String getModeName(TempMode mode) {
  switch(mode) {
    case MODO_TE: return "Té";
    case MODO_CAFE: return "Café";
    case MODO_MATE: return "Mate";
    case MODO_HERVIR: return "Hervir";
    default: return "Reloj";
  }
}

void setupWebServer() {
  // Página principal
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    const char* html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Pava Electrica Inteligente</title>
  <style>
    * { margin: 0; padding: 0; box-sizing: border-box; }
    body {
      font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
      background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
      min-height: 100vh;
      display: flex;
      justify-content: center;
      align-items: center;
      padding: 20px;
    }
    .container {
      background: white;
      border-radius: 20px;
      padding: 40px;
      box-shadow: 0 20px 60px rgba(0,0,0,0.3);
      max-width: 500px;
      width: 100%;
    }
    h1 {
      text-align: center;
      color: #333;
      margin-bottom: 30px;
      font-size: 28px;
    }
    .gauge-container {
      position: relative;
      width: 250px;
      height: 250px;
      margin: 30px auto;
    }
    svg { width: 100%; height: 100%; }
    .gauge-bg { fill: none; stroke: #e0e0e0; stroke-width: 20; }
    .gauge-fill { 
      fill: none; 
      stroke: #667eea; 
      stroke-width: 20; 
      stroke-linecap: round;
      transition: stroke-dasharray 0.3s ease;
    }
    .temp-display {
      position: absolute;
      top: 50%;
      left: 50%;
      transform: translate(-50%, -50%);
      text-align: center;
    }
    .temp-value {
      font-size: 48px;
      font-weight: bold;
      color: #333;
    }
    .temp-unit { font-size: 24px; color: #666; }
    .info-grid {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 15px;
      margin-top: 30px;
    }
    .info-card {
      background: #f5f5f5;
      padding: 20px;
      border-radius: 10px;
      text-align: center;
    }
    .info-label {
      font-size: 14px;
      color: #666;
      margin-bottom: 5px;
    }
    .info-value {
      font-size: 20px;
      font-weight: bold;
      color: #333;
    }
    .status {
      margin-top: 20px;
      padding: 15px;
      border-radius: 10px;
      text-align: center;
      font-weight: bold;
      font-size: 18px;
    }
    .status.heating {
      background: #ffebee;
      color: #c62828;
    }
    .status.idle {
      background: #e8f5e9;
      color: #2e7d32;
    }
    .controls {
      margin-top: 30px;
    }
    .controls h2 {
      font-size: 18px;
      color: #333;
      margin-bottom: 15px;
      text-align: center;
    }
    .button-grid {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 10px;
    }
    .temp-button {
      padding: 15px;
      border: 2px solid #667eea;
      border-radius: 10px;
      background: white;
      color: #667eea;
      font-weight: bold;
      font-size: 16px;
      cursor: pointer;
      transition: all 0.3s ease;
    }
    .temp-button:hover {
      background: #f0f0f0;
      transform: translateY(-2px);
    }
    .temp-button:active {
      transform: translateY(0);
    }
    .temp-button.active {
      background: #667eea;
      color: white;
    }
    .temp-button:disabled {
      opacity: 0.5;
      cursor: not-allowed;
    }
    .stop-button {
      margin-top: 15px;
      width: 100%;
      padding: 15px;
      border: none;
      border-radius: 10px;
      background: #c62828;
      color: white;
      font-weight: bold;
      font-size: 16px;
      cursor: pointer;
      transition: all 0.3s ease;
    }
    .stop-button:hover {
      background: #b71c1c;
    }
    .stop-button:disabled {
      opacity: 0.5;
      cursor: not-allowed;
    }
    .about {
      margin-top: 30px;
      padding: 20px;
      background: #f9f9f9;
      border-radius: 10px;
      border-left: 4px solid #667eea;
    }
    .about h3 {
      font-size: 16px;
      color: #333;
      margin-bottom: 15px;
    }
    .about ul {
      list-style: none;
      padding: 0;
    }
    .about li {
      padding: 8px 0;
      color: #666;
      font-size: 14px;
      display: flex;
      align-items: center;
    }
    .about li:before {
      content: "•";
      color: #667eea;
      font-weight: bold;
      font-size: 20px;
      margin-right: 10px;
    }
  </style>
</head>
<body>
  <div class="container">
    <h1>PavaTech v2</h1>
    
    <div class="gauge-container">
      <svg viewBox="0 0 200 200">
        <circle class="gauge-bg" cx="100" cy="100" r="80"/>
        <circle id="gauge" class="gauge-fill" cx="100" cy="100" r="80"
                transform="rotate(-90 100 100)"
                stroke-dasharray="0 502"/>
      </svg>
      <div class="temp-display">
        <div class="temp-value" id="temp">--</div>
        <div class="temp-unit">&deg;C</div>
      </div>
    </div>
    
    <div class="info-grid">
      <div class="info-card">
        <div class="info-label">Modo</div>
        <div class="info-value" id="mode">--</div>
      </div>
      <div class="info-card">
        <div class="info-label">Objetivo</div>
        <div class="info-value" id="target">--</div>
      </div>
    </div>
    
    <div id="status" class="status idle">Esperando</div>

    <div class="controls">
      <h2>Control de Temperatura</h2>
      <div class="button-grid">
        <button class="temp-button" onclick="startHeating(70)" id="btn-te">Te (70&deg;C)</button>
        <button class="temp-button" onclick="startHeating(80)" id="btn-mate">Mate (80&deg;C)</button>
        <button class="temp-button" onclick="startHeating(90)" id="btn-cafe">Cafe (90&deg;C)</button>
        <button class="temp-button" onclick="startHeating(100)" id="btn-hervir">Hervir (100&deg;C)</button>
      </div>
      <button class="stop-button" onclick="stopHeating()" id="btn-stop">Detener</button>
    </div>

    <div class="about">
      <h3>Integrantes:</h3>
      <ul>
        <li>Valentin Rimasa</li>
        <li>Martin Skef</li>
        <li>Juan Quiroga</li>
      </ul>
    </div>
  </div>

  <script>
    let currentHeating = false;

    function updateData() {
      fetch('/data')
        .then(response => response.json())
        .then(data => {
          document.getElementById('temp').textContent = data.temp.toFixed(1);
          document.getElementById('mode').textContent = data.mode;
          document.getElementById('target').textContent = data.target + ' C';
          
          currentHeating = data.heating;
          
          const status = document.getElementById('status');
          if (data.heating) {
            status.textContent = 'Calentando...';
            status.className = 'status heating';
          } else {
            status.textContent = 'Lista';
            status.className = 'status idle';
          }
          
          const percent = (data.temp / 100) * 502;
          document.getElementById('gauge').setAttribute('stroke-dasharray', percent + ' 502');

          updateButtons(data.heating, data.target);
        });
    }

    function updateButtons(heating, target) {
      const buttons = document.querySelectorAll('.temp-button');
      buttons.forEach(btn => {
        btn.disabled = heating;
        btn.classList.remove('active');
      });

      if (heating) {
        if (target == 70) document.getElementById('btn-te').classList.add('active');
        else if (target == 90) document.getElementById('btn-cafe').classList.add('active');
        else if (target == 80) document.getElementById('btn-mate').classList.add('active');
        else if (target == 100) document.getElementById('btn-hervir').classList.add('active');
      }

      document.getElementById('btn-stop').disabled = !heating;
    }

    function startHeating(temp) {
      fetch('/start?temp=' + temp)
        .then(() => updateData())
        .catch(err => console.error('Error:', err));
    }

    function stopHeating() {
      fetch('/stop')
        .then(() => updateData())
        .catch(err => console.error('Error:', err));
    }
    
    updateData();
    setInterval(updateData, 1000);
  </script>
</body>
</html>
)rawliteral";
    request->send(200, "text/html", html);
  });
  
  // API endpoint para datos
  server.on("/data", HTTP_GET, [](AsyncWebServerRequest *request){
    String json = "{";
    json += "\"temp\":" + String(TempActual) + ",";
    json += "\"mode\":\"" + getModeName(ModoActual) + "\",";
    json += "\"target\":" + String(TempObjetivo) + ",";
    json += "\"heating\":" + String(Calentando ? "true" : "false");
    json += "}";
    request->send(200, "application/json", json);
  });

  // Endpoint para iniciar calentamiento
  server.on("/start", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("temp")) {
      int temp = request->getParam("temp")->value().toInt();
      if (temp == 70 || temp == 80 || temp == 90 || temp == 100) {
        TempObjetivo = temp;
        Calentando = true;
        digitalWrite(RELAY_PIN, HIGH);
        animationStep = 0;
        playBeep();
        request->send(200, "text/plain", "OK");
      } else {
        request->send(400, "text/plain", "Invalid temperature");
      }
    } else {
      request->send(400, "text/plain", "Missing temperature parameter");
    }
  });

  // Endpoint para detener calentamiento
  server.on("/stop", HTTP_GET, [](AsyncWebServerRequest *request){
    Calentando = false;
    digitalWrite(RELAY_PIN, LOW);
    ModoActual = MODO_RELOJ;
    playBeep();
    request->send(200, "text/plain", "OK");
  });
}