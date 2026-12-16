# Guía del desarrollador — HTCC_AB01_LoRa_RSSI_Scanner

Documentación técnica del firmware `HTCC_AB01_LoRa_RSSI_Scanner.ino` (443 líneas, RadioLib 7.7.1, Heltec CubeCell HTCC-AB01). Explica arquitectura, funciones, constantes, flujo, persistencia EEPROM, medición y extensiones.

---

## 1. Arquitectura del firmware

El sketch es **monolítico y secuencial**: un `setup()` que inicializa radio + LoRaWAN + sesión, y un `loop()` no bloqueante basado en `millis()` que alterna entre re-join y mediciones. Todo el estado es global o estático; **no hay heap en el loop ni clases `String`**.

Capas:

```
┌────────────────────────────────────────────────────────────┐
│ loop()  — máquina de estados temporal (millis)              │
│   ├─ re-join con backoff si !node.isActivated()             │
│   └─ doMeasurement() cada 30 s                              │
├────────────────────────────────────────────────────────────┤
│ Servicios                                                   │
│   ├─ tryJoin() / applyNodeConfig()                          │
│   ├─ loadSession() / saveNoncesToEeprom() / saveSession…()  │
│   ├─ printMeasOk() / printMeasNoAck() / formatLine()        │
│   └─ stateDecode()                                          │
├────────────────────────────────────────────────────────────┤
│ Stack                                                       │
│   ├─ RadioLib: SX1262 radio, LoRaWANNode (OTAA, Clase A)    │
│   └─ Core CubeCell: Serial (UART0→CP2102), EEPROM emulada   │
└────────────────────────────────────────────────────────────┘
```

Dependencias:

```cpp
#include <RadioLib.h>   // LoRaWANNode, SX1262, Module
#include <EEPROM.h>     // EEPROM emulada del core CubeCell
#include <stdarg.h>
#include <stdio.h>
#include "credentials.h" // joinEui, devEui, appKey, nwkKey (gitignored)
```

---

## 2. Constantes y configuración

| Macro | Valor | Uso |
|---|---|---|
| `FW_VERSION` | `"1.0"` | Banner `[BOOT]` |
| `SERIAL_BAUD` | `115200` | `Serial.begin()` |
| `MEASURE_INTERVAL_MS` | `30000UL` | Intervalo entre mediciones |
| `JOIN_RETRY_BASE_MS` | `10000UL` | Backoff inicial |
| `JOIN_RETRY_MAX_MS` | `120000UL` | Backoff máximo |
| `RADIO_RETRY_MS` | `5000UL` | Reintento init radio/node |
| `EEPROM_SESSION_OFFSET` | `64` | Inicio del bloque de sesión |
| `EEPROM_MAGIC_JOINED` | `0x5A` | Byte 0: sesión completa |
| `EEPROM_MAGIC_NONCES` | `0x5B` | Byte 0: solo nonces |
| `SESS_MARKER1` | `0x5B` | Byte 1 del bloque completo |
| `EEPROM_ARENA_SIZE` | `512` | `EEPROM.begin(512)` |
| `SESS_NONCES_OFF` | `EEPROM_SESSION_OFFSET + 2` = 66 | Inicio buffer nonces |
| `SESS_SESSION_OFF` | `SESS_NONCES_OFF + RADIOLIB_LORAWAN_NONCES_BUF_SIZE` | Inicio buffer sesión |
| `SESS_SAVE_EVERY_UPLINKS` | `10` | Guardado periódico de sesión |
| `RF_FREQUENCY` | `916100000` | Informativo (canal 9 AU915 SB2) |
| `TX_OUTPUT_POWER` | `14` | dBm (`radio.setOutputPower`) |
| `SF_FIXED` | `7` | SF de las mediciones |
| `DR_SF7` | `5` | DR5 AU915 = SF7/BW125 |
| `BANDWIDTH_HZ` | `125000` | Informativo |
| `CODING_RATE_VAL` | `5` | CR 4/5 |
| `UPLINK_FPORT` | `1` | fPort |
| `UPLINK_CONFIRMED` | `true` | Uplink confirmado |

Un `#error` de compilación valida que `SESS_SESSION_OFF + RADIOLIB_LORAWAN_SESSION_BUF_SIZE <= EEPROM_ARENA_SIZE`.

Macro de log:

```cpp
#define debug(fmt, ...) Serial.printf(fmt, ##__VA_ARGS__)
```

Objetos globales:

```cpp
Module mod(35, 38, 47, 39);   // NSS=35, DIO1=38, RST=47, BUSY=39 (pines internos ASR6501)
SX1262 radio(&mod);
const LoRaWANBand_t Region = AU915;
const uint8_t subBand = 2;
LoRaWANNode node(&radio, &Region, subBand);
```

Buffers y estado (todos estáticos/globales):

| Variable | Tipo | Uso |
|---|---|---|
| `downlinkData[256]` | `uint8_t[]` | Buffer de recepción de downlink |
| `downlinkLen` | `size_t` | In/out length para `sendReceive` |
| `lineBuf[128]` | `char[]` | Buffer estático para `formatLine` |
| `gMeasCount` | `uint32_t` | Contador de mediciones |
| `gUplinksSinceSave` | `uint16_t` | Uplinks desde último guardado completo |
| `gNextMeasureAt` | `uint32_t` | `millis()` de próxima medición |
| `gNextJoinAt` | `uint32_t` | `millis()` de próximo intento de join |
| `gJoinBackoffMs` | `uint32_t` | Backoff actual (10 s → 120 s) |

---

## 3. Funciones

### 3.1 `static const char* stateDecode(int16_t s)`

Mapea códigos de retorno de RadioLib a texto legible. Devuelve `"OK"` para `RADIOLIB_ERR_NONE`, nombres para errores comunes (`CHIP_NOT_FOUND`, `PACKET_TOO_LONG`, `RX_TIMEOUT`, `MIC_MISMATCH`, `NOT_JOINED`, `NO_JOIN_ACCEPT`, `CHECKSUM_MISMATCH`, `NONCES_DISCARDED`, `SESSION_DISCARDED`), y también `NEW_SESSION` / `SESSION_RESTORED` (códigos positivos de `activateOTAA()`). Default: `"UNKNOWN"`.

### 3.2 Persistencia EEPROM

Layout del bloque (offset 64):

```
Offset 64                 [magic0] [magic1]
Offset 66                 nonces   (RADIOLIB_LORAWAN_NONCES_BUF_SIZE bytes)
Offset 66+NONCES_SIZE     session  (RADIOLIB_LORAWAN_SESSION_BUF_SIZE bytes)
```

| magic0 | magic1 | Significado |
|---|---|---|
| `0x5A` | `0x5B` | Bloque completo: nonces + session válidos |
| `0x5B` | `0x00` | Solo nonces (join previo fallido; DevNonce persistido) |
| otro | — | Vacío / primer arranque |

- **`saveNoncesToEeprom()`**: escribe magic `0x5B 0x00`, copia `node.getBufferNonces()` y hace `EEPROM.commit()`. Se llama **siempre** que un join falla, para que el DevNonce avance y se persista (evita el error -1116 del UG56).
- **`saveSessionToEeprom()`**: escribe magic `0x5A 0x5B`, copia nonces y `node.getBufferSession()`, `commit()`, y resetea `gUplinksSinceSave = 0`.
- **`saveSessionThrottled()`**: incrementa `gUplinksSinceSave`; al llegar a `SESS_SAVE_EVERY_UPLINKS` (10) llama a `saveSessionToEeprom()`. Balancea desgaste de flash y persistencia del frame counter.
- **`loadSession()`**: llamada en `setup()` antes de `activateOTAA()`.
  - Si `0x5A 0x5B`: lee nonces y session a buffers estáticos; `node.setBufferNonces(nonces)` (si falla → `false`); luego `node.setBufferSession(session)` (si falla → `false`, pero los nonces quedan cargados para conservar DevNonce); si ambos OK → `true`.
  - Si `0x5B 0x00`: lee y aplica solo nonces (`setBufferNonces`), devuelve `false` (requiere join).
  - Si no hay magic: log de primer arranque, `false`.

### 3.3 `static void applyNodeConfig(void)`

Tras join o restauración: `setADR(false)`, `setDwellTime(false)`, `setDatarate(DR_SF7)` (DR5). Loguea `[CFG] ADR=OFF Dwell=OFF SF=7 (DR5=… ) maxPayload=… B`.

### 3.4 `static bool tryJoin(void)`

Llama a `node.activateOTAA()`:

- Si devuelve `RADIOLIB_LORAWAN_NEW_SESSION` o `RADIOLIB_LORAWAN_SESSION_RESTORED`:
  - `applyNodeConfig()`, resetea backoff a 10 s y `gNextJoinAt = 0`.
  - Si restaurada: log `[BOOT] Session restored from EEPROM, DevAddr=0x…`.
  - Si nueva: `saveSessionToEeprom()` y log `[JOIN] OTAA join OK, DevAddr=0x…`.
  - Devuelve `true`.
- Si falla:
  - `saveNoncesToEeprom()` (siempre).
  - Calcula `waitMs = gJoinBackoffMs` (mínimo `JOIN_RETRY_BASE_MS`), `gNextJoinAt = millis() + waitMs`.
  - Dobla backoff: `next = waitMs * 2`, con tope `JOIN_RETRY_MAX_MS` (120 s). Secuencia: 10 → 20 → 40 → 80 → 120 s.
  - Log `[JOIN] OTAA join failed: <motivo>, retrying in <s>s` y devuelve `false`.

### 3.5 Redondeo y formato

- **`roundToInt(float)`**: redondeo simétrico a entero (`v + 0.5` / `v - 0.5`).
- **`roundToTenths(float)`**: a décimas (`v * 10` redondeado).
- **`formatLine(const char* fmt, ...)`**: `vsnprintf(lineBuf, sizeof(lineBuf), fmt, ap)` sobre buffer estático.
  - **Motivo crítico**: el core CubeCell enlaza `--wrap=snprintf` a una implementación tiny-printf que corrompe formatos `%lu`/`%s` (verificado en campo). Por eso se usa `vsnprintf` directo de libc/newlib y **no** `snprintf`/`printf` del core para las líneas de medición. Tampoco se usa `%f` (evitado con los redondeadores).
  - Devuelve el número de caracteres que `vsnprintf` habría escrito; el llamador imprime `lineBuf` con `Serial.print(lineBuf)`.
- **`printMeasOk(uint32_t seq, uint32_t upMs, int rssiDbm, int snrTenths)`**: imprime
  `[MEAS] #%04lu up=%lums RSSI=%d dBm SNR=%s%d.%d dB SF=%d status=OK\r\n`
  (signo negativo opcional para SNR, décima separada por entero).
- **`printMeasNoAck(uint32_t seq, uint32_t upMs)`**: imprime
  `[MEAS] #%04lu up=%lums RSSI=N/A SNR=N/A SF=%d status=NO_ACK\r\n`.

### 3.6 `static void doMeasurement(void)`

Ciclo de medición (bloqueante durante la ventana de TX/RX):

1. `gMeasCount++`.
2. `payload[0] = (uint8_t)(gMeasCount & 0xFF)` (wrap 0..255).
3. `radio.standby()` (el radio estaba en `sleep()`).
4. `downlinkLen = sizeof(downlinkData)` (entrada: tamaño del buffer).
5. `state = node.sendReceive(payload, 1, UPLINK_FPORT, downlinkData, &downlinkLen, UPLINK_CONFIRMED, NULL, NULL)`.
   - `state > 0`: downlink/ACK recibido; `state` es el número de ventana RX (1 o 2) y `downlinkLen` la longitud real recibida.
     - **Lee `radio.getRSSI()` y `radio.getSNR()` inmediatamente**, antes de cualquier `sleep()` (los valores viven en la capa PHY y se pierden si se duerme el radio).
     - Convierte con `roundToInt`/`roundToTenths`, llama `printMeasOk(gMeasCount, millis(), rssiDbm, snrTenths)`.
     - Log `[DL] ACK/downlink port=1 len=<n> rxWin=<state>` y `saveSessionThrottled()`.
   - `state == RADIOLIB_ERR_NONE` (0): uplink transmitido sin downlink → `printMeasNoAck(...)`, log `[DL] No downlink received (ACK timeout)`, `saveSessionThrottled()`.
   - `state < 0`: error → log `[ERR] Uplink failed: <stateDecode(state)>`.
6. `radio.sleep()`.

Nota: el `fPort` que se loguea en `[DL]` es `UPLINK_FPORT` (constante), no un fPort de downlink.

### 3.7 `setup()`

1. `Serial.begin(115200)` y `delay(2000)` (espera al host Android / monitor).
2. Banners `[BOOT]` (versión y configuración).
3. Bucle `while ((state = radio.begin()) != RADIOLIB_ERR_NONE)`: loguea `[ERR] Radio init failed` y espera 5 s. Al salir: `radio.setDio2AsRfSwitch(true)` y `radio.setOutputPower(14)`; log `[BOOT] Radio init OK`.
   - No se llama `setTCXO()` (la HTCC-AB01 usa cristal de 32 MHz integrado, no TCXO).
4. Bucle `while ((state = node.beginOTAA(joinEui, devEui, nwkKey, appKey)) != RADIOLIB_ERR_NONE)`: reintento cada 5 s.
5. `node.scanGuard = 200;` (mitigación del bug de timers ×100 del stack nativo), `setADR(false)`, `setDwellTime(false)`.
6. `EEPROM.begin(512)` y `loadSession()`; log `[SESS] bloque completo disponible=SI/NO`.
7. `tryJoin()` (restaura sesión o hace join con backoff).
8. `gNextMeasureAt = millis()` → primera medición inmediata.
9. Log `[BOOT] Ready, starting measurement cycle (30000 ms, fPort 1)` y `Serial.flush()`.

### 3.8 `loop()`

```cpp
uint32_t now = millis();

if (!node.isActivated()) {
    if ((int32_t)(now - gNextJoinAt) >= 0) {
        radio.standby();
        tryJoin();
        now = millis();
    }
}

if ((int32_t)(now - gNextMeasureAt) >= 0) {
    doMeasurement();
    gNextMeasureAt += MEASURE_INTERVAL_MS;
    if ((int32_t)(gNextMeasureAt - millis()) <= 0) {
        gNextMeasureAt = millis() + MEASURE_INTERVAL_MS;
    }
}

delay(20);
```

- Las comparaciones de tiempo usan resta con cast a `int32_t` para tolerar el wrap de `millis()` a ~49 días.
- Si el ciclo de medición se retrasa más que el intervalo (p.ej. retries de TX), `gNextMeasureAt` se reajusta para no encadenar mediciones en ráfaga.
- Si no hay sesión activa, intenta re-join con el backoff calculado en `tryJoin()`. Mientras tanto, el bloque de medición también corre: `sendReceive()` fallará con `NOT_JOINED` y se loguea `[ERR] Uplink failed: NOT_JOINED` (el contador avanza).

---

## 4. Flujo principal

```
setup()
 ├─ Serial 115200 + delay 2s
 ├─ [BOOT] banners
 ├─ radio.begin() ──fallo──► delay 5s ──► reintentar
 ├─ setDio2AsRfSwitch(true) · setOutputPower(14)
 ├─ node.beginOTAA(joinEui, devEui, nwkKey, appKey) ──fallo──► delay 5s
 ├─ scanGuard=200 · setADR(false) · setDwellTime(false)
 ├─ EEPROM.begin(512) → loadSession()
 │      ├─ magic 0x5A 0x5B → setBufferNonces + setBufferSession
 │      ├─ magic 0x5B 0x00 → setBufferNonces (solo)
 │      └─ sin magic → nada
 ├─ tryJoin()
 │      ├─ activateOTAA() == NEW_SESSION → applyNodeConfig + saveSession
 │      ├─ activateOTAA() == SESSION_RESTORED → applyNodeConfig
 │      └─ fallo → saveNonces + backoff ×2 (máx 120s)
 ├─ gNextMeasureAt = millis()
 └─ [BOOT] Ready

loop()
 ├─ !isActivated() && now >= gNextJoinAt → standby + tryJoin()
 ├─ now >= gNextMeasureAt → doMeasurement()
 │      ├─ gMeasCount++ · payload = gMeasCount & 0xFF
 │      ├─ radio.standby() · sendReceive(confirmed, fPort 1)
 │      │      ├─ state > 0 → getRSSI/getSNR → printMeasOk → [DL] → saveThrottled
 │      │      ├─ state == 0 → printMeasNoAck → [DL] timeout → saveThrottled
 │      │      └─ state < 0 → [ERR] Uplink failed
 │      ├─ radio.sleep()
 │      └─ programar gNextMeasureAt (+30s, con resync)
 └─ delay(20)
```

---

## 5. Protocolo y decoder

### 5.1 Uplink

- fPort 1, 1 byte: `bytes[0] = gMeasCount & 0xFF`.
- Confirmado (solicita ACK MAC).
- El ACK llega como downlink sin payload (`len=0`); `sendReceive()` devuelve el número de ventana RX (> 0).

### 5.2 Downlink

No se procesa contenido. `downlinkData`/`downlinkLen` se usan solo para habilitar la lectura PHY y reportar `len`. No hay comandos.

### 5.3 `decoder.js`

- `decodeUplink(input)` — formato ChirpStack v4 / TTN v3. Valida `input.bytes` no vacío; si falta, devuelve `errors: ["Payload vacio"]`. `data.measurement = bytes[0]`. Si hay bytes extra, agrega warning.
- `Decode(fPort, bytes)` — wrapper de compatibilidad ChirpStack v3 que devuelve `decodeUplink({bytes, fPort}).data`.

---

## 6. Cómo modificar y extender

### 6.1 Cambiar el intervalo de medición

Editar `MEASURE_INTERVAL_MS`. Considerar duty cycle y límites del NS; con SF7 el tiempo en aire es ~50 ms. No bajar de forma agresiva (p.ej. <5 s) para no saturar el gateway/NS ni incumplir la regulación AU915.

### 6.2 Cambiar región / sub-banda

En el sketch:

```cpp
const LoRaWANBand_t Region = AU915;  // → EU868, US915, AS923, etc.
const uint8_t subBand = 2;           // ajustar a la sub-banda del gateway
```

- Revisar `DR_SF7`: el valor de DR para SF7/BW125 depende de la región (AU915 = 5; EU868 = 5; US915 = 3 para SF7/BW125). Consultar la tabla de data rates de la región en RadioLib.
- Actualizar `RF_FREQUENCY` (solo informativo), el gateway/NS, y los textos de banner/log si se desea.
- Ajustar `TX_OUTPUT_POWER` según límites regionales (EU868 suele 14 dBm, US915 ~20 dBm, AU915 ~30 dBm EIRP con antena).

### 6.3 Cambiar payload

Actualmente 1 byte contador en `doMeasurement()`. Para agregar datos (p. ej. timestamp, batería, sensor):

```cpp
uint8_t payload[4];
payload[0] = (uint8_t)(gMeasCount & 0xFF);
payload[1] = ...;
...
state = node.sendReceive(payload, sizeof(payload), UPLINK_FPORT, ...);
```

- Actualizar `decoder.js` en consecuencia y probar con `maxPayload` (`node.getMaxPayloadLen()` se loguea en `[CFG]`).
- Mantener el buffer de payload en stack/estático (tamaño fijo), sin `String`.

### 6.4 Agregar sensores (I2C/ADC/1-Wire)

- Inicializar el sensor en `setup()` (después de los banners, antes del loop).
- Leer en `doMeasurement()` **antes** del `sendReceive()` y empaquetar en el payload.
- **Cuidado con pines**: la HTCC-AB01 tiene pines específicos para I2C (SDA/SCL) y alimentación de sensores (Vext); no usar los pines internos del SX1262 (35, 38, 39, 47). Revisar el pinout del core CubeCell antes de cablear.
- Considerar alimentación del sensor (el nodo está siempre alimentado por USB, así que no hay restricción de deep sleep, pero sí de consumo del teléfono).
- Documentar el nuevo formato de payload en README y `decoder.js`.

### 6.5 Comandos de downlink

El firmware no tiene parser de downlink. Para añadir comandos, después de `state > 0` en `doMeasurement()`:

```cpp
if (downlinkLen > 0) {
    // procesar downlinkData[0..downlinkLen-1] según fPort si se captura
}
```

Nota: `sendReceive()` actualmente recibe `fPort` de salida vía puntero (`NULL`); para leer el fPort del downlink hay que pasar una variable `uint8_t dlPort` y revisar la firma de RadioLib 7.7.1.

### 6.6 Cambiar la persistencia EEPROM

El layout está fijado en offset 64 con magics en los bytes 64–65. Si se cambia el tamaño de los buffers de RadioLib o la versión del stack, el `#error` de compilación avisará si no cabe en 512 B. **No cambiar los magics** sin invalidar explosivamente la EEPROM (los bloques viejos se interpretarían mal); convención segura: si se cambia el layout, incrementar `EEPROM_SESSION_OFFSET` o usar nuevos valores de magic.

### 6.7 Cambiar el formato de salida

Usar siempre `formatLine()` + `Serial.print(lineBuf)` para nuevas líneas con `%lu`/`%s`/`%d`; no usar `snprintf`/`printf` del core (bug tiny-printf) ni `%f`. Si la línea crece, aumentar `lineBuf` (actualmente 128 bytes) y el buffer `downlinkData` solo si se necesita un downlink mayor.

---

## 7. API interna

| Firma | Descripción | Retorno |
|---|---|---|
| `static const char* stateDecode(int16_t s)` | Traduce código RadioLib a texto | Texto estático |
| `static void saveNoncesToEeprom(void)` | Persiste magic `0x5B 0x00` + nonces | — |
| `static void saveSessionToEeprom(void)` | Persiste magic `0x5A 0x5B` + nonces + session | — |
| `static void saveSessionThrottled(void)` | Guarda sesión cada 10 uplinks | — |
| `static bool loadSession(void)` | Carga EEPROM al nodo (pre-`activateOTAA`) | `true` si bloque completo válido |
| `static void applyNodeConfig(void)` | ADR OFF, Dwell OFF, DR5 (SF7) | — |
| `static bool tryJoin(void)` | Join/restore OTAA con backoff | `true` si hay sesión |
| `static int roundToInt(float v)` | Redondeo a entero | `int` |
| `static int roundToTenths(float v)` | Redondeo a décimas | `int` |
| `static int formatLine(const char* fmt, ...)` | `vsnprintf` seguro sobre `lineBuf` | Caracteres formateados |
| `static void printMeasOk(uint32_t seq, uint32_t upMs, int rssiDbm, int snrTenths)` | Línea `[MEAS] status=OK` | — |
| `static void printMeasNoAck(uint32_t seq, uint32_t upMs)` | Línea `[MEAS] status=NO_ACK` | — |
| `static void doMeasurement(void)` | Ciclo TX confirmado + RX + métricas | — |
| `void setup(void)` | Inicialización completa | — |
| `void loop(void)` | Re-join y medición periódica | — |

---

## 8. Decisiones de diseño relevantes

1. **RadioLib en lugar de `LoRaWan_APP.h`** (SDK nativo): control fino de buffers de nonces/sesión para persistencia EEPROM, acceso directo a `getRSSI()`/`getSNR()` del SX1262 y manejo explícito de OTAA/Clase A.
2. **EEPROM offset 64 con magic 0x5A/0x5B**: preserva la sesión y los nonces entre resets sin tocar la configuración del core; evita el error -1116 del UG56.
3. **Nonces guardados también en join fallido**: el DevNonce debe avanzar aunque el servidor no acepte; si no se guarda, un reset reutiliza el mismo DevNonce y el UG56 lo rechaza.
4. **`formatLine()` con `vsnprintf`**: evita el wrapper tiny-printf del core que corrompe `%lu`/`%s`. Redondeo manual para no depender de `%f`.
5. **RSSI/SNR leídos inmediatamente after `sendReceive() > 0`**: antes de `radio.sleep()`; de lo contrario los registros PHY se pierden.
6. **`scanGuard = 200`**: mitigación preventiva del bug de temporizadores ×100 del stack nativo CubeCell.
7. **Sin deep sleep**: la placa está alimentada por USB y debe mantener el serial activo hacia el teléfono; solo el radio duerme.
8. **Sin heap en loop**: buffers estáticos (`downlinkData`, `lineBuf`, buffers de sesión locales `static`), sin `String`.
9. **`downlinkLen` como in/out**: se inicializa con `sizeof(downlinkData)` antes de `sendReceive()`; no se usa el valor de retorno como longitud.
10. **Backoff exponencial 10→120 s**: evita martillear el gateway/NS y mantiene el serial informativo.

---

## 9. Compilación y verificación

```bash
arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board .
arduino-cli board list
arduino-cli upload -p /dev/ttyUSB0 --fqbn CubeCell:CubeCell:CubeCell-Board .
```

- Core: `CubeCell:CubeCell` **1.4.0**; librería: **RadioLib 7.7.1**.
- Tamaño esperado (auditoría): Flash ~53 % (~70 KB/131 KB), RAM ~19 % (~3 KB/16 KB). Vigilar RAM > 90 % al añadir buffers.
- Para pruebas de serial sin placa: las líneas se validan visualmente por `[BOOT]`/`[JOIN]`/`[MEAS]`; ver `docs/datasheet.md` para la tabla de códigos de error.
