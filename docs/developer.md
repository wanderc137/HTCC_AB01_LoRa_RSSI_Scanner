# HTCC_AB01_LoRa_RSSI_Scanner — Guía de desarrollador

Documento técnico del firmware y del flujo Node-RED que implementan la **doble medición de cobertura LoRaWAN** sobre Heltec CubeCell HTCC-AB01 + Milesight UG56.

## 1. Arquitectura general

```text
CubeCell HTCC-AB01 (RadioLib 7.7.1)
  │  uplink confirmado fPort 1, 1 byte (contador)
  ▼
Milesight UG56 — Network Server embebido
  │  ACK de capa MAC (RX1/RX2, Clase A)
  │  + flujo Node-RED: LoRa Input → function → LoRa Output
  │  downlink aplicación fPort 2, 4 bytes (eco, RSSI uplink, SNR×10)
  ▼
CubeCell: sendReceive() retorna > 0
  ├─ lee radio.getRSSI()/getSNR() del downlink → porcentaje ->
  ├─ si fPort == 2 y len >= 4, parsea RSSI uplink → porcentaje <-
  └─ imprime [NNN]:->XX%,<-YY% por Serial 115200 8N1
```

## 2. Archivos

| Archivo | Rol |
|---|---|
| `HTCC_AB01_LoRa_RSSI_Scanner.ino` | Firmware Arduino completo |
| `credentials.h` | Credenciales reales del nodo (local, ignorado por git) |
| `credentials.example.h` | Plantilla de credenciales |
| `decoder.js` | Decoder de referencia para el payload de 1 byte |
| `gateway/node-red-flow.example.json` | Flujo Node-RED exportado para el UG56 (DevEUI de ejemplo) |
| `docs/datasheet.md` | Manual de operación |
| `docs/developer.md` | Este documento |
| `docs/BITACORA.md` | Historial de decisiones y pruebas |

## 3. Dependencias y configuración

- Core Arduino **CubeCell 1.4.0** (FQBN `CubeCell:CubeCell:CubeCell-Board`).
- **RadioLib 7.7.1** (`LoRaWANNode`, `LoRaWANEvent_t`, `SX1262`).
- Placa por USB; puerto habitual `/dev/ttyUSB0` (puede cambiar; verificar con `arduino-cli board list`).
- Región **AU915**, sub-banda 2, OTAA LoRaWAN 1.0.x, Clase A, SF7 fijo, ADR OFF, dwell OFF, TX 14 dBm.
- Credenciales reales en `credentials.h`; nunca se publican.

Constantes relevantes del sketch:

| Constante | Valor | Uso |
|---|---:|---|
| `FW_VERSION` | `"1.0"` | Versión visible solo si se activa debug |
| `SERIAL_BAUD` | `115200` | Puerto USB-serial 8N1 |
| `MEASURE_INTERVAL_MS` | `30000UL` | Intervalo entre mediciones |
| `JOIN_RETRY_BASE_MS` / `JOIN_RETRY_MAX_MS` | `10000` / `120000` | Backoff de re-join 10→20→40→80→120 s |
| `RADIO_RETRY_MS` | `5000` | Reintento de init de radio/nodo |
| `EEPROM_SESSION_OFFSET` | `64` | Inicio del bloque de sesión en EEPROM emulada |
| `EEPROM_MAGIC_JOINED` / `EEPROM_MAGIC_NONCES` | `0x5A` / `0x5B` | Marcadores de bloque completo / solo nonces |
| `SESS_SAVE_EVERY_UPLINKS` | `10` | Guardado periódico de sesión |
| `TX_OUTPUT_POWER` | `14` | Potencia de transmisión (dBm) |
| `SF_FIXED` / `DR_SF7` | `7` / `5` | SF7 / DR5 en AU915 |
| `UPLINK_FPORT` / `UPLINK_CONFIRMED` | `1` / `true` | Uplink confirmado con contador |
| `DL_FPORT` | `2` | Puerto del downlink de aplicación con RSSI uplink |
| `DL_PAYLOAD_LEN` | `4` | Largo esperado del downlink de aplicación |

## 4. Ciclo principal

### `setup()`

1. `Serial.begin(115200)` y espera de 2 s.
2. `radio.begin()` con reintento cada 5 s; configura `setDio2AsRfSwitch(true)` y `setOutputPower(14)`.
3. `node.beginOTAA(joinEui, devEui, nwkKey, appKey)` con reintento cada 5 s.
4. Configura `node.scanGuard = 200`, `setADR(false)`, `setDwellTime(false)`.
5. `EEPROM.begin(512)` y `loadSession()`: si hay bloque completo (`0x5A 0x5B`) restaura sesión/nonces; si hay solo nonces (`0x5B 0x00`) evita reutilizar DevNonce.
6. `tryJoin()`: activa sesión restaurada o hace join OTAA; guarda sesión tras join exitoso y nonces siempre que falle.
7. Deja la primera medición lista de inmediato (`gNextMeasureAt = millis()`).

### `loop()`

- Si `node.isActivated()` es falso y vence `gNextJoinAt`, reintenta `tryJoin()` con backoff.
- Si vence `gNextMeasureAt`, llama `doMeasurement()` y programa el siguiente ciclo a 30 s (sin acumular deriva si el ciclo se atrasó).

### `doMeasurement()`

1. Incrementa `gMeasCount`; arma `payload[0] = gMeasCount & 0xFF`.
2. `radio.standby()`, prepara `downlinkData[256]`, `downlinkLen`, `memset(&eventDown, 0, ...)`.
3. Llama:
   ```cpp
   node.sendReceive(payload, sizeof(payload), UPLINK_FPORT,
                    downlinkData, &downlinkLen,
                    UPLINK_CONFIRMED, NULL, &eventDown);
   ```
4. Si `state > 0`:
   - Lee `radio.getRSSI()` y `radio.getSNR()` inmediatamente, antes de `radio.sleep()`.
   - `roundToInt()` / `roundToTenths()` evitan `printf` flotante.
   - Si `downlinkLen >= DL_PAYLOAD_LEN && eventDown.fPort == DL_FPORT`, decodifica:
     - `downlinkData[0]`: eco del contador uplink (informativo, se ignora para el cálculo);
     - `(int8_t)downlinkData[1]`: RSSI del uplink medido por el gateway;
     - `(int16_t)(downlinkData[2] | (downlinkData[3] << 8))`: SNR×10 LE (parseado y disponible para depuración; el porcentaje se calcula con RSSI).
   - Convierte ambos RSSI con `rssiToLevel()` y llama `printMeasOk()`.
   - `saveSessionThrottled()` guarda sesión cada 10 uplinks.
5. Si `state == RADIOLIB_ERR_NONE`: no hubo downlink/ACK; imprime `printMeasNoAck()`.
6. Si `state < 0`: error de radio; solo se registra si `debug()` está activo (en la versión de campo no se imprime).
7. `radio.sleep()`.

## 5. Salida serial y formateo

Funciones:

```cpp
static int  formatLine(const char* fmt, ...);        // vsnprintf newlib sobre lineBuf[128]
static int  rssiToLevel(int rssiDbm);                // -30..-123 dBm → 0..100
static void printMeasOk(uint32_t seq, int rssiDbm,
                        bool haveCellToGw, int cellToGwLevel);
static void printMeasNoAck(uint32_t seq);
```

Formatos:

```cpp
"[%03lu]:->%d%%,<-%d%%\r\n"   // ACK + downlink aplicación fPort 2
"[%03lu]:->%d%%,<-N/A\r\n"    // ACK pero sin downlink aplicación
"[%03lu]:->N/A,<-N/A\r\n"     // sin ACK / error de recepción
```

`rssiToLevel()`:

```cpp
if (rssiDbm >= -30)  return 100;
if (rssiDbm <= -123) return 0;
return ((rssiDbm + 123) * 100) / 93;
```

**Bug del core CubeCell**: el core envuelve `snprintf` con tiny-printf (`--wrap=snprintf`) y corrompe formatos `%lu`/`%s`. No usar `snprintf` directo para las líneas; mantener `formatLine()` con `vsnprintf` de newlib y buffers estáticos. `debug()` es una macro no-op en la versión de campo; si se activa, recordar que imprime por Serial y puede romper el formato limpio percibido por la app.

## 6. Persistencia de sesión en EEPROM

- EEPROM emulada del core, tamaño 512 B, bloque en offset 64.
- Layout compatible con el proyecto de referencia `HTCC_AB01_AMG8833_Thermal`:
  - byte 0 = `0x5A` (join completo) o `0x5B` (solo nonces);
  - byte 1 = `0x5B` para bloque completo;
  - luego `RADIOLIB_LORAWAN_NONCES_BUF_SIZE`; a continuación `RADIOLIB_LORAWAN_SESSION_BUF_SIZE`.
- `saveNoncesToEeprom()` se ejecuta siempre que falla un join para que DevNonce avance.
- `saveSessionToEeprom()` guarda sesión + nonces tras un join exitoso y periódicamente cada 10 uplinks.
- Si se borra la EEPROM o se cambia de firmware sin persistencia, el UG56 puede responder `-1116 NO_JOIN_ACCEPT` por DevNonce repetido.

## 7. Integración Node-RED en el UG56

El gateway Milesight UG56 expone nodos `LoRa Input` y `LoRa Output` del plugin Milesight conectados al MQTT interno del Network Server. El flujo incluido en `gateway/node-red-flow.example.json` contiene:

1. **LoRa Input (NS embebido)**: recibe cada uplink con campos `deveui`, `fport`, `rssi`, `snr`, `payload` (base64), `fcnt`, etc.
2. **function (Filtrar DevEUI + armar 4 bytes)**:
   - filtra `deveui` (comparación sin distinguir mayúsculas) y `fport == 1`;
   - toma `rssi` y `snr` del uplink; si no son numéricos usa `-128` y `0`;
   - limita RSSI a `int8` (-128..127) y SNR×10 a `int16`;
   - toma el primer byte del payload base64 como eco del contador (o `fcnt & 0xff` si el payload está vacío);
   - arma 4 bytes: `[eco, rssiInt8, snr10LE_lo, snr10LE_hi]` y los pasa como string hex en `msg.payload`.
3. **LoRa Output (Downlink RSSI/SNR fPort 2)**: `eui` = DevEUI del nodo, `payloadType: "hex"`, `port: 2`, `confirmed: false`.

Al importar el ejemplo, reemplazar el DevEUI `0102030405060708` por el real (en la función y en el nodo de salida). El flujo real del gateway y sus credenciales no se versionan.

Sin el flujo, el nodo sigue recibiendo ACK y mostrando `->`; `<-` queda en `N/A`. El downlink de aplicación puede llegar en el mismo ciclo o en el siguiente: el nodo lo procesa al volver de `sendReceive()` y `<-` normalmente corresponde al uplink anterior. El byte de eco está disponible en payload para futuras correlaciones, aunque la versión actual no descarta un RSSI por eco distinto.

## 8. Compilar y probar

```bash
arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board .
arduino-cli board list
arduino-cli upload -p /dev/ttyUSB0 --fqbn CubeCell:CubeCell:CubeCell-Board .
```

- Cerrar Cutecom antes de subir firmware (toma el puerto).
- Prueba local: `stty -F /dev/ttyUSB0 115200 raw -echo && cat /dev/ttyUSB0` o abrir Cutecom en `/dev/ttyUSB0` 115200 8N1 sin flow control.
- Verificación de campo esperada: una línea cada 30 s con `->XX%` y `<-YY%`; con gateway apagado, `[NNN]:->N/A,<-N/A`.
- Tamaño de compilación de referencia: **84 980 bytes** (64% de programa).

## 9. Extensiones sugeridas

- Agregar un modo de configuración por serial (solo si se mantiene el formato de línea o se usa un prefijo claro).
- Incluir en el payload de uplink el contador completo de 2 bytes para trazabilidad más allá de 255.
- Validar el eco del downlink contra el contador del uplink para descartar asociaciones viejas.
- Exponer RSSI/SNR crudos (dBm/dB) en una línea de diagnóstico opcional separada de la línea de campo.
- Añadir pruebas de integración con un gateway/NS de laboratorio y registro CSV en la app de teléfono.

## 10. Seguridad

- No commitear `credentials.h`, claves de aplicación, contraseñas del gateway, tokens de Node-RED ni capturas con secretos.
- El flujo de ejemplo usa DevEUI ficticio; el flujo real del UG56 se mantiene en el gateway.
- Revisar los límites del instrumento (escala aproximada, SF7 fijo, dependencia del gateway/Node-RED) antes de usarlo para decisiones operativas.

