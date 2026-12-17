window.REC_CAST = [[0.0, "o", "\u001b[2J\u001b[H"], [0.05, "o", "\n"], [0.1, "o", "  \u001b[96m\u001b[1mEscáner de cobertura LoRaWAN\u001b[0m\n"], [0.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [0.35, "o", "  \n"], [0.57, "o", "             \u001b[97m\u001b[1mDoble medición RSSI/SNR en ambos sentidos\u001b[0m\n"], [0.79, "o", "             \u001b[90mHeltec CubeCell HTCC-AB01 · RadioLib 7.7.1\u001b[0m\n"], [1.01, "o", "             \u001b[90mAU915 sub-banda 2 · OTAA · Clase A · SF7 fijo\u001b[0m\n"], [1.23, "o", "  \n"], [1.45, "o", "             \u001b[96mhttps://github.com/wanderc137/HTCC_AB01_LoRa_RSSI_Scanner\u001b[0m\n"], [1.67, "o", "             \u001b[96mhttps://wanderc137.github.io/HTCC_AB01_LoRa_RSSI_Scanner/\u001b[0m\n"], [6.0, "o", "\u001b[2J\u001b[H"], [6.05, "o", "\n"], [6.1, "o", "  \u001b[96m\u001b[1m0:06 · EL PROBLEMA\u001b[0m\n"], [6.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [6.35, "o", "  Un compañero lleva el gateway Milesight UG56 con power bank.\n"], [6.57, "o", "  Vos caminás la faena con el teléfono y la CubeCell en USB OTG.\n"], [6.79, "o", "  \n"], [7.01, "o", "  El teléfono alimenta la placa y lee su puerto serial (CP2102).\n"], [7.23, "o", "  Una app de terminal muestra una línea cada 30 segundos.\n"], [7.45, "o", "  \n"], [7.67, "o", "  Pregunta: ¿cuánto llega la señal en cada punto del recorrido?\n"], [7.89, "o", "  \n"], [8.11, "o", "  \u001b[90mLa placa mide la señal que recibe del gateway y, con ayuda\u001b[0m\n"], [8.33, "o", "  \u001b[90mdel Network Server, también la que el gateway recibe de la placa.\u001b[0m\n"], [18.0, "o", "\u001b[2J\u001b[H"], [18.05, "o", "\n"], [18.1, "o", "  \u001b[96m\u001b[1m0:18 · HARDWARE\u001b[0m\n"], [18.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [18.35, "o", "  \u001b[93mHeltec CubeCell HTCC-AB01\u001b[0m  ->  ASR6501 + SX1262 (SiP)\n"], [18.57, "o", "  Antena 915 MHz, USB-C, puente USB-UART CP2102\n"], [18.79, "o", "  Serial: 115200 baudios, 8N1, sin control de flujo\n"], [19.01, "o", "  \n"], [19.23, "o", "  \u001b[93mGateway Milesight UG56\u001b[0m  ->  Network Server embebido + Node-RED\n"], [19.45, "o", "  Región AU915, sub-banda 2, perfil ClassA-OTAA-SF7\n"], [19.67, "o", "  \n"], [19.89, "o", "  La placa se alimenta desde el teléfono por OTG (o power bank).\n"], [32.0, "o", "\u001b[2J\u001b[H"], [32.05, "o", "\n"], [32.1, "o", "  \u001b[96m\u001b[1m0:32 · DOBLE MEDICIÓN\u001b[0m\n"], [32.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [32.35, "o", "  1. Cada 30 s la placa envía un uplink CONFIRMADO a fPort 1 (1 byte).\n"], [32.57, "o", "  2. El gateway responde ACK/downlink; la placa lee radio.getRSSI()/getSNR()\n"], [32.79, "o", "     antes de radio.sleep() -> mide \u001b[92mgateway -> CubeCell\u001b[0m  (\u001b[92m->\u001b[0m)\n"], [33.01, "o", "  3. El Network Server del UG56 conoce el RSSI/SNR del uplink de la placa.\n"], [33.23, "o", "  4. Un flujo Node-RED arma un downlink de aplicación en fPort 2 con esos\n"], [33.45, "o", "     valores; la placa lo parsea -> mide \u001b[92mCubeCell -> gateway\u001b[0m  (\u001b[92m<-\u001b[0m)\n"], [33.67, "o", "  \n"], [33.89, "o", "  Resultado: una línea por ciclo con los dos sentidos.\n"], [34.11, "o", "  \u001b[90mLa medición <- puede llegar en el mismo ciclo o en el siguiente.\u001b[0m\n"], [48.0, "o", "\u001b[2J\u001b[H"], [48.05, "o", "\n"], [48.1, "o", "  \u001b[96m\u001b[1m0:48 · NODE-RED EN EL UG56\u001b[0m\n"], [48.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [48.35, "o", "  \u001b[96m[LoRa Input]\u001b[0m -> \u001b[96m[function]\u001b[0m -> \u001b[96m[LoRa Output]\u001b[0m\n"], [48.57, "o", "  \n"], [48.79, "o", "  function: filtra DevEUI y fPort 1; arma 4 bytes en hex:\n"], [49.01, "o", "    byte 0     = eco del contador del uplink\n"], [49.23, "o", "    byte 1     = RSSI del uplink (int8, dBm)\n"], [49.45, "o", "    bytes 2-3  = SNR x10 (int16 little-endian)\n"], [49.67, "o", "  \n"], [49.89, "o", "  LoRa Output: mismo DevEUI, fPort 2, payloadType hex, confirmed false\n"], [50.11, "o", "  \n"], [50.33, "o", "  El flujo corre dentro del gateway y queda persistente.\n"], [50.55, "o", "  \u001b[90mLas credenciales y el DevEUI real no se publican en el repositorio.\u001b[0m\n"], [64.0, "o", "\u001b[2J\u001b[H"], [64.05, "o", "\n"], [64.1, "o", "  \u001b[96m\u001b[1m1:04 · FIRMWARE\u001b[0m\n"], [64.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [64.35, "o", "  node.sendReceive(payload, 1, fPort=1, confirmed=true, ..., &eventDown);\n"], [64.57, "o", "  \n"], [64.79, "o", "  if (state > 0) {\n"], [65.01, "o", "    float rssi = radio.getRSSI();   \u001b[90m// leer ANTES de radio.sleep()\u001b[0m\n"], [65.23, "o", "    float snr  = radio.getSNR();\n"], [65.45, "o", "    if (downlinkLen >= 4 && eventDown.fPort == 2) {\n"], [65.67, "o", "      int8_t rssiGw = (int8_t)downlinkData[1];\n"], [65.89, "o", "      cellToGwLevel = rssiToLevel(rssiGw);\n"], [66.11, "o", "    }\n"], [66.33, "o", "  }\n"], [66.55, "o", "  \n"], [66.77, "o", "  Escala: 100% >= -30 dBm ... 0% <= -123 dBm (lineal en 93 dB)\n"], [80.0, "o", "\u001b[2J\u001b[H"], [80.05, "o", "\n"], [80.1, "o", "  \u001b[96m\u001b[1m1:20 · SALIDA SERIAL · 115200 8N1\u001b[0m\n"], [80.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [80.35, "o", "  \u001b[92m[001]:->100%,<-94%\u001b[0m\n"], [80.57, "o", "  \u001b[92m[002]:->100%,<-87%\u001b[0m\n"], [80.79, "o", "  \u001b[93m[003]:->100%,<-N/A\u001b[0m\n"], [81.01, "o", "  \u001b[93m[004]:->N/A,<-N/A\u001b[0m\n"], [81.23, "o", "  \n"], [81.45, "o", "  \u001b[92m->\u001b[0m  gateway hacia CubeCell (RSSI/SNR del downlink/ACK)\n"], [81.67, "o", "  \u001b[92m<-\u001b[0m  CubeCell hacia gateway (RSSI/SNR del uplink, vía Node-RED)\n"], [81.89, "o", "  N/A: sin medición disponible en ese ciclo\n"], [94.0, "o", "\u001b[2J\u001b[H"], [94.05, "o", "\n"], [94.1, "o", "  \u001b[96m\u001b[1m1:34 · CÓMO EJECUTARLO\u001b[0m\n"], [94.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [94.35, "o", "  arduino-cli compile --fqbn \"CubeCell:CubeCell:CubeCell-Board\" .\n"], [94.57, "o", "  arduino-cli board list\n"], [94.79, "o", "  arduino-cli upload -p /dev/ttyUSB0 --fqbn \"CubeCell:CubeCell:CubeCell-Board\" .\n"], [95.01, "o", "  stty -F /dev/ttyUSB0 115200 raw -echo && cat /dev/ttyUSB0\n"], [95.23, "o", "  \n"], [95.45, "o", "  \u001b[90mTambién: Cutecom -> /dev/ttyUSB0, 115200, 8N1\u001b[0m\n"], [95.67, "o", "  \n"], [95.89, "o", "  Requisitos: nodo enrolado en el NS del UG56 y flujo Node-RED activo.\n"], [96.11, "o", "  Credenciales en credentials.h (no se publica; ver credentials.example.h).\n"], [102.0, "o", "\u001b[2J\u001b[H"], [102.05, "o", "\n"], [102.1, "o", "  \u001b[96m\u001b[1mCIERRE\u001b[0m\n"], [102.15, "o", "  \u001b[90m------------------------------------------------------------------------------------------------\u001b[0m\n\n"], [102.35, "o", "  \u001b[97m\u001b[1mDocumentación completa en README.md y docs/\u001b[0m\n"], [102.57, "o", "  \n"], [102.79, "o", "  \u001b[96mhttps://wanderc137.github.io/HTCC_AB01_LoRa_RSSI_Scanner/\u001b[0m\n"], [103.01, "o", "  \u001b[96mhttps://github.com/wanderc137/HTCC_AB01_LoRa_RSSI_Scanner\u001b[0m\n"], [103.23, "o", "  \n"], [103.45, "o", "  Gracias por recorrer el proyecto.\n"]];
window.REC_META = {
  "repo": "HTCC_AB01_LoRa_RSSI_Scanner",
  "subtitle": "Doble medición RSSI/SNR en ambos sentidos con Node-RED",
  "description": "Escáner portátil de cobertura LoRaWAN sobre Heltec CubeCell HTCC-AB01: uplink confirmado cada 30 s, gateway Milesight UG56 y línea serial con la señal en ambos sentidos.",
  "repo_url": "https://github.com/wanderc137/HTCC_AB01_LoRa_RSSI_Scanner",
  "page_url": "https://wanderc137.github.io/HTCC_AB01_LoRa_RSSI_Scanner/",
  "poster_text": "Doble medición RSSI/SNR: gateway hacia CubeCell y CubeCell hacia gateway cada 30 s, visible en el teléfono por USB OTG.",
  "commands": [
    "arduino-cli compile --fqbn \"CubeCell:CubeCell:CubeCell-Board\" .",
    "arduino-cli board list",
    "arduino-cli upload -p /dev/ttyUSB0 --fqbn \"CubeCell:CubeCell:CubeCell-Board\" .",
    "stty -F /dev/ttyUSB0 115200 raw -echo && cat /dev/ttyUSB0"
  ],
  "chapters": [
    {
      "time": "0:06",
      "label": "EL PROBLEMA",
      "title": "Caminar la faena con el gateway en un power bank"
    },
    {
      "time": "0:18",
      "label": "HARDWARE",
      "title": "HTCC-AB01, CP2102 y Milesight UG56"
    },
    {
      "time": "0:32",
      "label": "DOBLE MEDICIÓN",
      "title": "Uplink confirmado y downlink de aplicación"
    },
    {
      "time": "0:48",
      "label": "NODE-RED",
      "title": "LoRa Input, función y LoRa Output"
    },
    {
      "time": "1:04",
      "label": "FIRMWARE",
      "title": "sendReceive, getRSSI y getSNR antes de sleep"
    },
    {
      "time": "1:20",
      "label": "SALIDA SERIAL",
      "title": "Formato [NNN]:->XX%,<-YY%"
    },
    {
      "time": "1:34",
      "label": "CÓMO EJECUTARLO",
      "title": "Compilar, subir y leer el puerto"
    },
    {
      "time": "1:42",
      "label": "CIERRE",
      "title": "Documentación y enlaces"
    }
  ],
  "width": 104,
  "height": 34,
  "duration": 108.0,
  "title": "Escáner de cobertura LoRaWAN"
};
