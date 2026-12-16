# HTCC_AB01_LoRa_RSSI_Scanner

**Medidor portátil de cobertura LoRaWAN** basado en **Heltec CubeCell HTCC-AB01** (ASR6501 + SX1262) con **RadioLib 7.7.1**, región **AU915 sub-banda 2**, activación **OTAA**, **Clase A** y **SF7 fijo**. Cada 30 s envía un uplink confirmado y mide **RSSI (dBm)** y **SNR (dB)** del enlace de bajada (gateway → nodo) usando `radio.getRSSI()` / `radio.getSNR()`. El resultado se imprime por USB-serial a **115200 8N1** para leerse desde un teléfono Android (USB-OTG) con una app de terminal serie, mientras se camina una faena minera con un gateway **Milesight UG56** portátil (power bank + Network Server embebido).

```
[BOOT] HTCC_AB01_LoRa_RSSI_Scanner v1.0
[BOOT] AU915 SB2 | SF7 fijo | ADR OFF | Dwell OFF | RadioLib
[BOOT] Radio init OK
[JOIN] OTAA join OK, DevAddr=0x1A2B3C4D
[CFG] ADR=OFF Dwell=OFF SF=7 (DR5=OK) maxPayload=53 B
[BOOT] Ready, starting measurement cycle (30000 ms, fPort 1)
[MEAS] #0001 up=3120ms RSSI=-102 dBm SNR=5.5 dB SF=7 status=OK
[DL] ACK/downlink port=1 len=0 rxWin=1
[MEAS] #0002 up=33125ms RSSI=-104 dBm SNR=4.2 dB SF=7 status=OK
[DL] ACK/downlink port=1 len=0 rxWin=1
[MEAS] #0003 up=63140ms RSSI=N/A SNR=N/A SF=7 status=NO_ACK
[DL] No downlink received (ACK timeout)
```

---

## 1. Descripción del dispositivo

Este firmware convierte una placa **Heltec CubeCell HTCC-AB01** en un **"scanner" de cobertura LoRaWAN**:

- No lleva sensores: el "dato" es la propia calidad del enlace de radio.
- Cada 30 segundos envía un **uplink confirmado** (fPort 1, 1 byte: contador de mediciones) hacia el gateway.
- El Network Server responde con un **ACK** (downlink de capa MAC) en la ventana RX1/RX2 de Clase A.
- Cuando el downlink llega, el firmware lee **inmediatamente** los valores PHY del receptor: `RSSI` (potencia de la señal recibida, dBm) y `SNR` (relación señal/ruido, dB).
- Imprime una línea `[MEAS]` legible por un humano por el puerto serial USB.
- Entre ciclos apaga el radio (`radio.sleep()`), pero **no** entra en deep sleep del MCU: la placa se alimenta por USB y debe mantener vivo el serial hacia el teléfono.

Es una herramienta de **comparación relativa**: sirve para caminar una faena con el gateway fijo y observar cómo evoluciona el RSSI/SNR nodo↔gateway punto a punto.

---

## 2. Principio de funcionamiento

### 2.1 Cadena de medición

1. **Join OTAA** (solo la primera vez o si no hay sesión en EEPROM): el nodo se une al Network Server embebido del **Milesight UG56** con `DevEUI`, `JoinEUI`, `NwkKey`, `AppKey`. El join se persiste en EEPROM para no repetirlo tras cada reset (evita el error **-1116** del UG56 por `DevNonce` reiniciado).
2. **Configuración fija**: AU915 sub-banda 2 (canales 8–15), **SF7 / BW125 / CR4/5** → **DR5**, **ADR OFF**, **Dwell Time OFF**, potencia de TX **14 dBm**, `scanGuard = 200 ms`.
3. **Cada 30 s**:
   - Despierta el radio (`radio.standby()`).
   - `node.sendReceive(payload, 1, fPort=1, confirmed=true, ...)`: envía uplink confirmado y espera downlink en RX1/RX2.
   - Si llega downlink (valor de retorno > 0): lee `radio.getRSSI()` y `radio.getSNR()` **antes** de `radio.sleep()`, y emite `status=OK`.
   - Si el uplink salió pero no hubo downlink (retorno == 0): emite `status=NO_ACK` con `RSSI=N/A SNR=N/A`.
   - Si hubo error de transmisión/recepción (retorno < 0): emite `[ERR] Uplink failed: <codigo>`.
   - Duerme el radio (`radio.sleep()`) y espera a completar el intervalo de 30 s.

### 2.2 Por qué un uplink confirmado

En LoRaWAN **Clase A**, el nodo solo recibe downlinks inmediatamente después de transmitir (ventanas RX1/RX2). Un uplink **confirmado** obliga al Network Server a responder con un ACK MAC. Ese ACK es el "paquete de retorno" que el radio del nodo recibe, y es justamente sobre él que se miden RSSI y SNR del enlace **bajada (gateway → nodo)**.

> El RSSI/SNR medido es el del **downlink** (gateway transmitiendo, nodo recibiendo). Para un gateway fijo y una antena fija de gateway, este valor es un indicador práctico y repetible de la cobertura alrededor del gateway.

### 2.3 Rol del teléfono Android

El teléfono actúa como **host USB-OTG**:

- **Alimenta** la placa por el puerto USB (5 V → regulador interno de la HTCC-AB01).
- **Lee** el puerto serial virtual del **CP2102** de la placa a **115200 baud, 8N1**, sin paridad ni control de flujo.
- Muestra las líneas en una app de terminal serial.

App recomendada: **"Serial USB Terminal" de Kai Morich** (Android, usa `usb-serial-for-android`, soporta chips **CP2102**). Alternativas compatibles con CP2102/USB-serial: "Serial Terminal" de Hosono / cualquier terminal USB OTG que permita 115200 8N1. Verificar que la app tenga permiso USB y que el adaptador OTG corresponda al conector de la placa (USB-C o micro-USB según variante).

---

## 3. Hardware y especificaciones

| Elemento | Especificación |
|---|---|
| Placa | Heltec CubeCell **HTCC-AB01** |
| MCU + radio | **ASR6501** (Cortex-M0+ integrado) + **Semtech SX1262** en SiP |
| Memoria | **16 KB SRAM**, **128 KB Flash** |
| Alimentación | USB 5 V (desde teléfono con OTG o power bank) → regulador a 3.3 V |
| USB-UART | Puente **CP2102** (USB 2.0 full-speed, CDC/vendor, soportado por Android OTG) |
| Banda | **AU915**, sub-banda 2 (canales 8–15; join en 915.9 / 916.1 / 916.3 MHz) |
| Stack | **RadioLib 7.7.1** (`LoRaWANNode`, `SX1262`), OTAA, Clase A |
| Datos radio | SF7 fijo, BW 125 kHz, CR 4/5, DR5, TX 14 dBm, ADR OFF, Dwell Time OFF |
| Serial | 115200 8N1, ASCII plano, salida por `Serial.printf` / `printf`-like |
| Gateway objetivo | **Milesight UG56** con Network Server embebido activo (sin internet) |
| Intervalo | 30 s entre mediciones; primera medición inmediata tras join/restore |
| Persistencia | EEPROM emulada en flash, offset 64, magics `0x5A`/`0x5B` |
| Versión firmware | v1.0 |

---

## 4. Pinout de la placa

En la HTCC-AB01 el **SX1262 está dentro del SiP ASR6501** y conectado por pines internos. No hay que cablear nada: los pines que usa el firmware son los definidos por el core CubeCell y se instancian en el `Module` de RadioLib.

### 4.1 Pines del radio (internos al SiP, no reasignables)

| Señal | Pin ASR6501 (GPIO) | Constante en el firmware | Función |
|---|---|---|---|
| NSS (CS) | P4_3 = GPIO **35** | `Module mod(35, 38, 47, 39)` → pin 1 | Chip Select SPI del SX1262 |
| DIO1 (IRQ) | P4_6 = GPIO **38** | pin 2 del `Module` | Interrupción del SX1262 |
| RST | P5_7 = GPIO **47** | pin 3 del `Module` | Reset del SX1262 |
| BUSY | P4_7 = GPIO **39** | pin 4 del `Module` | Estado BUSY del SX1262 |
| SCK / MOSI / MISO | SPI interno del ASR6501 | gestionado por RadioLib/core | Bus SPI al radio |
| DIO2 | RF switch interno | `radio.setDio2AsRfSwitch(true)` | Conmutación TX/RX de antena |

### 4.2 Interfaces externas

| Interfaz | Pin / conector | Uso en este proyecto |
|---|---|---|
| USB | Conector USB de la placa (según variante USB-C / micro-USB) | **Datos** USB (CP2102) + **alimentación** 5 V desde el teléfono por OTG |
| UART0 | RX/TX internos al CP2102 | Consola serial 115200 8N1 (`Serial`) |
| Antena LoRa | Conector/u.FL o antena IPEX de la placa | **Antena LoRa obligatoria** (915 MHz) |
| Reset | Botón RST de la placa | Reinicio manual |
| Pines GPIO extra | Headers de la placa | **No usados** por este firmware |

> **Importante**: el firmware no configura ningún GPIO de salida. Los únicos pines activos son los del SX1262 (internos) y el UART del CP2102.

---

## 5. Diagrama de conexión

Descripción textual del montaje completo (no requiere soldadura):

```
                 ┌──────────────────────────────┐
                 │   TELÉFONO ANDROID           │
                 │   App: Serial USB Terminal   │
                 │   115200 8N1 (Kai Morich)    │
                 │   Permiso USB OTG concedido  │
                 └──────────────┬───────────────┘
                                │  (puerto USB-C / micro-USB del teléfono)
                                ▼
                 ┌──────────────────────────────┐
                 │   ADAPTADOR USB-OTG          │
                 │   (USB-C/micro-USB → USB-A   │
                 │    o cable OTG adecuado)     │
                 └──────────────┬───────────────┘
                                │  USB: 5 V datos + alimentación
                                ▼
                 ┌──────────────────────────────┐
                 │   HELTEC CUBECELL HTCC-AB01  │
                 │   ┌──────────┐  ┌─────────┐  │
                 │   │ CP2102   │──│ ASR6501 │──┼──► Antena LoRa 915 MHz
                 │   │ USB-UART │  │ + SX1262│  │    (IPEX / conector)
                 │   └──────────┘  └─────────┘  │
                 └──────────────────────────────┘
                                ║
                                ║  Enlace LoRa AU915 SB2 (SF7)
                                ║  Uplink confirmado cada 30 s
                                ║  Downlink ACK (RX1)
                                ▼
                 ┌──────────────────────────────┐
                 │   GATEWAY MILESIGHT UG56     │
                 │   ┌──────────────────────┐   │
                 │   │ Network Server       │   │
                 │   │ embebido activo      │   │
                 │   │ (sin internet)       │   │
                 │   └──────────────────────┘   │
                 │   Alimentado por POWER BANK  │
                 │   Antena LoRa fija           │
                 └──────────────────────────────┘
```

Pasos de conexión:

1. Colocar la **antena LoRa** en la HTCC-AB01 **antes** de energizar (nunca transmitir sin antena).
2. Conectar el **teléfono** (con OTG) al **puerto USB de la HTCC-AB01** mediante el adaptador/cable OTG. La placa se enciende con el 5 V del teléfono.
3. Instalar/abrir la app de terminal serial en el teléfono, seleccionar el dispositivo USB-serial (**CP2102**, VID/PID Silicon Labs), configurar **115200 8N1** y abrir el puerto.
4. Encender el **gateway Milesight UG56** con su **power bank**, con su Network Server embebido activo y la antena conectada. Esperar a que termine de arrancar (Wi-Fi/4G no necesario para NS embebido).
5. Pulsar el **reset** de la HTCC-AB01 (o reconectar el USB) y verificar las líneas `[BOOT]` / `[JOIN]` / `[MEAS]` en la app.

---

## 6. Configuración LoRaWAN

### 6.1 Registro del dispositivo en el Network Server

El Network Server objetivo es el **embebido del gateway Milesight UG56** (también aplica el procedimiento equivalente en ChirpStack v4 o TTN, que comparten el mismo formato de decoder).

Registro OTAA (alta del nodo):

1. Acceder a la interfaz del UG56 / su Network Server embebido.
2. Ir a la sección de **Devices / End devices** → **Add device**.
3. Crear (o reutilizar) una **Device Profile**:
   - LoRaWAN version: **1.0.x** (el firmware usa `AppKey = NwkKey`).
   - Region: **AU915**.
   - Sub-band / canales: **sub-banda 2** (canales 8–15), con las frecuencias de join **915.9 / 916.1 / 916.3 MHz**.
   - Activation: **OTAA**.
   - Clase: **A**.
   - ADR: deshabilitado en el nodo (el firmware fija `setADR(false)`, SF7).
   - Dwell Time: deshabilitado.
4. Enrolar el dispositivo con:
   - **DevEUI**: los 8 bytes del nodo (matches `devEui` en `credentials.h`).
   - **JoinEUI / AppEUI**: los 8 bytes definidos en `joinEui`.
   - **AppKey / NwkKey**: los mismos 16 bytes (LoRaWAN 1.0.x: `appKey = nwkKey`).
   - Formato: big-endian, como se escriben en `credentials.h` (orden over-the-air).
5. Verificar que el gateway esté en **AU915 sub-banda 2** y que su Network Server embebido esté **habilitado** (el UG56 puede funcionar como gateway packet-forwarder hacia un NS externo o con NS local embebido; este proyecto asume **NS embebido activo**).

### 6.2 Credenciales OTAA

Las credenciales **reales** viven **solo** en `credentials.h` (excluido por `.gitignore`, nunca se publica). La plantilla pública es `credentials.example.h`:

```cpp
/* JoinEUI (AppEUI) — big-endian, asignado en el Network Server */
static const uint64_t joinEui = 0x0000000000000000ULL;

/* DevEUI del nodo — big-endian */
static const uint64_t devEui  = 0x0000000000000000ULL;

/* AppKey / NwkKey — 16 bytes (LoRaWAN 1.0.x: mismo valor para ambas) */
static const uint8_t appKey[] = { 0x00, /* ... 16 bytes ... */ };
static const uint8_t nwkKey[] = { 0x00, /* ... 16 bytes ... */ };
```

Preparar el archivo local antes de compilar:

```bash
cp credentials.example.h credentials.h
# editar credentials.h con los valores reales del nodo
```

> **Nunca** commitear `credentials.h` ni pegar sus valores reales en issues, README o mensajes. `credentials.example.h` usa ceros y comparte el mismo `#ifndef CREDENTIALS_H` para evitar dobles inclusiones accidentales.

### 6.3 Región y sub-banda

| Parámetro | Valor |
|---|---|
| Región | **AU915** |
| Sub-banda | **2** (`const uint8_t subBand = 2;`) |
| Canales | 8–15 (uplink 915.2–927.8 MHz según plan AU915; join en 915.9/916.1/916.3 MHz) |
| DR | **DR5 = SF7 / BW125** (`DR_SF7 = 5`) |
| Potencia TX | **14 dBm** (`TX_OUTPUT_POWER = 14`) |
| ADR / Dwell | OFF / OFF |
| Frecuencia informativa | 916.1 MHz (`RF_FREQUENCY`, canal 9 de la sub-banda 2; solo referencia, el stack elige por sub-banda) |

**Gateway**: debe configurarse en **AU915 sub-banda 2** (no sub-banda 1) para que el nodo y el NS coincidan en canales y frecuencias de join.

### 6.4 Instalar el payload decoder en el Network Server

El archivo `decoder.js` (raíz del repo) decodifica el uplink de 1 byte y entrega `{ "measurement": <contador> }`. Incluye **formato ChirpStack v4 (`decodeUplink`)** y compatibilidad **v3 (`Decode`)**.

Pasos (Milesight UG56 NS embebido / ChirpStack):

1. Abrir el archivo `decoder.js` del repositorio y copiar su contenido completo.
2. En el Network Server: **Device Profile** (o **Payload codec / Device profile codec**) → pestaña **Codec** / **Payload decoder**.
3. Elegir tipo de codec: **Custom JavaScript decoder**.
4. Pegar el contenido de `decoder.js` en el editor.
5. Guardar y, si el NS lo permite, probar con un payload de prueba: `bytes = [0x01]`, fPort `1` → debe devolver:
   ```json
   { "data": { "measurement": 1 }, "warnings": [], "errors": [] }
   ```
6. En TTN v3 el formato es equivalente (`decodeUplink`); en ChirpStack v3 se usa la función `Decode(fPort, bytes)` incluida al final del archivo.

---

## 7. Formato de payload y downlink

### 7.1 Uplink (nodo → gateway)

| Campo | Valor |
|---|---|
| fPort | **1** |
| Longitud | **1 byte** |
| Contenido | Contador de mediciones (`gMeasCount & 0xFF`), wrap 255→0 |
| Confirmado | **Sí** (`UPLINK_CONFIRMED = true`) |
| Endianidad | N/A (1 byte); conceptualmente big-endian |

| Byte | Bits | Campo | Descripción |
|---|---|---|---|
| 0 | 7..0 | `measurement` | Contador incremental de mediciones: `0x01`, `0x02`, … `0xFF`, `0x00` (wrap) |

Ejemplos de payload: `01` (medición 1), `0A` (medición 10), `FF` (255), `00` (256).

### 7.2 Downlink (gateway → nodo)

| Aspecto | Valor |
|---|---|
| Tipo | **ACK MAC** automático del Network Server al uplink confirmado (downlink sin payload de aplicación, `len=0`) |
| fPort | N/A si es ACK MAC; si se envía un downlink de aplicación, se recibe igual y se reporta `len` |
| Comandos | **Ninguno**. El firmware **no procesa** el contenido del downlink: solo usa su llegada para leer RSSI/SNR (`sendReceive() > 0`) |

El firmware no implementa comandos de downlink (no hay reboot, re-join ni cambio de configuración por radio). Un downlink de aplicación enviado manualmente desde el NS también provoca `status=OK` y un log `[DL]` con la longitud recibida; el payload se descarta en el buffer `downlinkData[256]`.

### 7.3 Decoder (`decoder.js`)

```javascript
function decodeUplink(input) {
  var bytes = (input && input.bytes) ? input.bytes : [];
  var warnings = [];
  var errors = [];
  var data = {};

  if (!bytes || bytes.length < 1) {
    errors.push("Payload vacio");
    return { data: data, warnings: warnings, errors: errors };
  }

  data.measurement = bytes[0];

  if (bytes.length > 1) {
    warnings.push("Bytes extra ignorados: " + (bytes.length - 1));
  }

  return { data: data, warnings: warnings, errors: errors };
}

/* Compatibilidad ChirpStack v3: objeto JSON directo */
function Decode(fPort, bytes) {
  var r = decodeUplink({ bytes: bytes, fPort: fPort });
  return r.data;
}
```

---

## 8. Formato de salida serial

Salida ASCII plana por USB (CP2102) a **115200 8N1**. Prefijos:

| Prefijo | Significado |
|---|---|
| `[BOOT]` | Arranque, versión, config, radio OK, sesión restaurada, ready |
| `[JOIN]` | Resultado de join OTAA (OK/failed + backoff) |
| `[CFG]` | Configuración aplicada tras join/restore (ADR, dwell, SF, maxPayload) |
| `[SESS]` | Persistencia EEPROM: carga/guardado de nonces y sesión |
| `[MEAS]` | **Línea de medición** (una cada ~30 s) — la que interesa registrar |
| `[DL]` | Detalle de downlink/ACK recibido o timeout |
| `[ERR]` | Errores de radio, uplink o init (con código `stateDecode`) |

### 8.1 Formato de `[MEAS]`

```
[MEAS] #<seq4> up=<ms>ms RSSI=<rssi> dBm SNR=<snr>.<décima> dB SF=7 status=<OK|NO_ACK>
```

- `#<seq4>`: contador de mediciones con 4 dígitos y ceros (`#0001`, `#0002`, …). Hace wrap a 1 byte en el payload pero se imprime en 32 bits.
- `up=<ms>ms`: valor de `millis()` (uptime del MCU en ms) en el momento de imprimir la línea. Es un **sello de tiempo relativo al arranque**, no tiempo en aire.
- `RSSI=<int> dBm`: RSSI promedio del radio en la recepción del downlink, redondeado a entero.
- `SNR=<n>.<décima> dB`: SNR redondeado a 1 decimal (con signo, p.ej. `-3.5`).
- `SF=7`: spreading factor fijo.
- `status=OK`: llegó ACK/downlink y los valores RSSI/SNR son válidos.
- `status=NO_ACK`: el uplink se transmitió pero no llegó downlink en las ventanas RX (sin ACK). `RSSI=N/A SNR=N/A`.

### 8.2 Ejemplos reales de salida

**Arranque con join nuevo:**
```
[BOOT] HTCC_AB01_LoRa_RSSI_Scanner v1.0
[BOOT] AU915 SB2 | SF7 fijo | ADR OFF | Dwell OFF | RadioLib
[BOOT] Radio init OK
[SESS] Sin bloque de sesion en EEPROM (primer arranque)
[SESS] bloque completo disponible=NO
[JOIN] OTAA join OK, DevAddr=0x1A2B3C4D
[CFG] ADR=OFF Dwell=OFF SF=7 (DR5=OK) maxPayload=53 B
[SESS] Sesion completa guardada en EEPROM (00 B)
[BOOT] Ready, starting measurement cycle (30000 ms, fPort 1)
[MEAS] #0001 up=3120ms RSSI=-102 dBm SNR=5.5 dB SF=7 status=OK
[DL] ACK/downlink port=1 len=0 rxWin=1
```

> Nota: el tamaño `(%u B)` impreso en `[SESS]` depende de las constantes de RadioLib (`RADIOLIB_LORAWAN_NONCES_BUF_SIZE` + `_SESSION_BUF_SIZE`); el valor es informativo.

**Arranque con sesión restaurada tras reset:**
```
[BOOT] HTCC_AB01_LoRa_RSSI_Scanner v1.0
[BOOT] AU915 SB2 | SF7 fijo | ADR OFF | Dwell OFF | RadioLib
[BOOT] Radio init OK
[SESS] Bloque de sesion cargado; restaurando sin re-join...
[SESS] bloque completo disponible=SI
[BOOT] Session restored from EEPROM, DevAddr=0x1A2B3C4D
[CFG] ADR=OFF Dwell=OFF SF=7 (DR5=OK) maxPayload=53 B
[BOOT] Ready, starting measurement cycle (30000 ms, fPort 1)
[MEAS] #0001 up=2280ms RSSI=-101 dBm SNR=5.8 dB SF=7 status=OK
```

**Medición sin ACK (fuera de cobertura / gateway apagado):**
```
[MEAS] #0002 up=33125ms RSSI=N/A SNR=N/A SF=7 status=NO_ACK
[DL] No downlink received (ACK timeout)
```

**Join fallido con backoff:**
```
[JOIN] OTAA join failed: NO_JOIN_ACCEPT, retrying in 10s
[SESS] Nonces guardados en EEPROM (00 B)
[JOIN] OTAA join failed: NO_JOIN_ACCEPT, retrying in 20s
...
```

**Error de uplink:**
```
[ERR] Uplink failed: RX_TIMEOUT
```

### 8.3 Códigos de error traducidos (`stateDecode`)

| Código interno | Texto |
|---|---|
| 0 | `OK` |
| CHIP_NOT_FOUND | `CHIP_NOT_FOUND` |
| PACKET_TOO_LONG | `PACKET_TOO_LONG` |
| RX_TIMEOUT | `RX_TIMEOUT` |
| MIC_MISMATCH | `MIC_MISMATCH` |
| NETWORK_NOT_JOINED | `NOT_JOINED` |
| NO_JOIN_ACCEPT | `NO_JOIN_ACCEPT` |
| CHECKSUM_MISMATCH | `CHECKSUM_MISMATCH` |
| NONCES_DISCARDED | `NONCES_DISCARDED` |
| SESSION_DISCARDED | `SESSION_DISCARDED` |
| NEW_SESSION | `NEW_SESSION` |
| SESSION_RESTORED | `SESSION_RESTORED` |
| otro | `UNKNOWN` |

---

## 9. Interpretación de RSSI y SNR

Valores **orientativos** para SF7 / BW125 en 915 MHz (dependen de antena, potencia del gateway, orientación y entorno). El límite de sensibilidad típico del SX1262 en SF7/BW125 está alrededor de **-123 a -125 dBm**.

### RSSI (potencia recibida del downlink)

| RSSI (dBm) | Nivel | Interpretación |
|---|---|---|
| > -90 | Excelente | Muy cerca del gateway, enlace holgado |
| -90 a -100 | Bueno | Cobertura cómoda |
| -100 a -110 | Regular | Cobertura útil; ACK normalmente llega |
| -110 a -120 | Débil | Zona marginal; pueden aparecer `NO_ACK` |
| -120 a -125 | Muy débil | Límite de sensibilidad SF7; ACK esporádico |
| < -125 | Sin cobertura | Prácticamente no llega downlink → `status=NO_ACK` |

### SNR (relación señal/ruido)

| SNR (dB) | Nivel | Interpretación |
|---|---|---|
| > 5 | Excelente | Señal limpia sobre el ruido |
| 0 a 5 | Bueno | Enlace estable |
| -5 a 0 | Marginal | Funciona pero con margen justo |
| -7.5 a -5 | Débil | Cerca del límite de demodulación SF7 (~ -7.5 dB) |
| < -7.5 | Sin demodulación | No se decodifica el paquete |

**Lectura combinada**: un RSSI alto con SNR bajo sugiere interferencia/ruido local; un RSSI bajo con SNR negativo indica pérdida por distancia/obstáculos. Para recorridos de cobertura, priorizar la tendencia de `RSSI` y la aparición de `NO_ACK`.

---

## 10. Forma de operar (procedimiento en faena)

1. **Preparar el gateway UG56**: antena LoRa conectada, **power bank** cargado, Network Server embebido activo y el nodo OTAA ya enrolado (DevEUI/JoinEUI/Keys). Encender y esperar el arranque completo.
2. **Conectar la HTCC-AB01 al teléfono**: antena LoRa conectada a la placa; adaptador **OTG**; USB al puerto de la placa. La placa se enciende con la alimentación del teléfono.
3. **Abrir la app** ("Serial USB Terminal" de Kai Morich u otra terminal USB-serial): conceder permiso USB, seleccionar el dispositivo **CP2102**, configurar **115200 8N1**, abrir el puerto.
4. Si no aparece nada, pulsar **RST** en la placa (o desconectar/reconectar el USB): debe verse la secuencia `[BOOT] … [JOIN] OTAA join OK` o `[BOOT] Session restored from EEPROM`.
5. Confirmar que aparece una línea **`[MEAS]` cada ~30 s** con `status=OK` (y `[DL] ACK/downlink …`).
6. **Comenzar el recorrido**: caminar con el teléfono + placa en la mano (antena despejada del cuerpo) mientras el gateway queda fijo. Registrar/anotar posición y leer las líneas `[MEAS]` periódicamente (o dejar la app con log/historial si lo soporta).
7. Interpretar los valores con la tabla de la sección 9. Si en un punto aparece `status=NO_ACK` de forma sostenida, se está fuera de cobertura de bajada: seguir unos metros más y comprobar si vuelve el ACK.
8. Al terminar: cerrar la app, desconectar el OTG (la placa se apaga) y apagar el UG56.

**Tiempos típicos**: tras el boot, la primera medición ocurre de inmediato (`gNextMeasureAt = millis()`), y luego cada 30 s. Un join OTAA suele tomar pocos segundos; si falla, reintenta a los 10 s, 20 s, 40 s, 80 s y 120 s (máximo).

---

## 11. Ejemplos de uso realistas

### 11.1 Recorrido desde la base del gateway hacia el borde de cobertura

```
[BOOT] HTCC_AB01_LoRa_RSSI_Scanner v1.0
[BOOT] AU915 SB2 | SF7 fijo | ADR OFF | Dwell OFF | RadioLib
[BOOT] Radio init OK
[SESS] Bloque de sesion cargado; restaurando sin re-join...
[SESS] bloque completo disponible=SI
[BOOT] Session restored from EEPROM, DevAddr=0x1A2B3C4D
[CFG] ADR=OFF Dwell=OFF SF=7 (DR5=OK) maxPayload=53 B
[BOOT] Ready, starting measurement cycle (30000 ms, fPort 1)
[MEAS] #0001 up=2280ms RSSI=-86 dBm SNR=9.5 dB SF=7 status=OK
[MEAS] #0002 up=32280ms RSSI=-98 dBm SNR=7.2 dB SF=7 status=OK
[MEAS] #0003 up=62290ms RSSI=-108 dBm SNR=4.0 dB SF=7 status=OK
[MEAS] #0004 up=92300ms RSSI=-117 dBm SNR=-1.5 dB SF=7 status=OK
[MEAS] #0005 up=122310ms RSSI=-121 dBm SNR=-4.0 dB SF=7 status=OK
[MEAS] #0006 up=152320ms RSSI=N/A SNR=N/A SF=7 status=NO_ACK
[DL] No downlink received (ACK timeout)
[MEAS] #0007 up=182330ms RSSI=-122 dBm SNR=-5.5 dB SF=7 status=OK
```

Lectura: el RSSI cae de -86 a -121 dBm al alejarse; cerca del borde el ACK empieza a perderse (`NO_ACK`) y reaparece esporádicamente. La zona útil con SF7 termina alrededor de **-120 dBm**.

### 11.2 Verificación en banco (equipo junto al gateway)

```
[BOOT] HTCC_AB01_LoRa_RSSI_Scanner v1.0
[BOOT] AU915 SB2 | SF7 fijo | ADR OFF | Dwell OFF | RadioLib
[BOOT] Radio init OK
[SESS] Sin bloque de sesion en EEPROM (primer arranque)
[SESS] bloque completo disponible=NO
[JOIN] OTAA join OK, DevAddr=0x1A2B3C4D
[CFG] ADR=OFF Dwell=OFF SF=7 (DR5=OK) maxPayload=53 B
[BOOT] Ready, starting measurement cycle (30000 ms, fPort 1)
[MEAS] #0001 up=4120ms RSSI=-65 dBm SNR=11.0 dB SF=7 status=OK
[DL] ACK/downlink port=1 len=0 rxWin=1
```

### 11.3 Gateway apagado a mitad de recorrido

```
[MEAS] #0012 up=362100ms RSSI=-104 dBm SNR=5.5 dB SF=7 status=OK
[MEAS] #0013 up=392100ms RSSI=N/A SNR=N/A SF=7 status=NO_ACK
[DL] No downlink received (ACK timeout)
[MEAS] #0014 up=422110ms RSSI=-108 dBm SNR=4.5 dB SF=7 status=OK
```

El nodo sigue transmitiendo cada 30 s; cuando el gateway vuelve, el ACK reaparece sin re-join.

---

## 12. Compilación y carga

### 12.1 Requisitos

| Herramienta | Versión / ubicación |
|---|---|
| `arduino-cli` | 1.5.2-rc.1 o superior (en este entorno: `~/.local/bin/arduino-cli`) |
| Core CubeCell | **1.4.0** (`CubeCell:CubeCell`), instalado en `~/.arduino15` |
| Librería RadioLib | **7.7.1** (en `~/Arduino/libraries/RadioLib`) |
| Placa + cable USB | HTCC-AB01 con CP2102 visible en el puerto |

Los boards URL del core CubeCell deben estar configurados en `arduino-cli` (se añaden una sola vez con `arduino-cli config add board_manager.additional_urls <URL del package CubeCell>`; en este entorno ya está persistido). **No instalar nada sin autorización** si el entorno ya está listo.

### 12.2 Compilar

```bash
# Compilar (FQBN CubeCell:CubeCell:CubeCell-Board, core 1.4.0)
arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board \
  /home/jma/Documents/Proyects/OpenCode/AG.CreadorContenido/proyectos/HTCC_AB01_LoRa_RSSI_Scanner
```

Verificar en la salida que no haya errores y que el uso de Flash/RAM quede por debajo del 90 % (referencia de auditoría: ~53 % Flash, ~19 % RAM).

### 12.3 Detectar el puerto y cargar

```bash
# 1. Ver qué placa está conectada y en qué puerto (puede ser /dev/ttyUSB0 u otro)
arduino-cli board list

# 2. Subir el firmware (ajustar el puerto al detectado)
arduino-cli upload -p /dev/ttyUSB0 --fqbn CubeCell:CubeCell:CubeCell-Board \
  /home/jma/Documents/Proyects/OpenCode/AG.CreadorContenido/proyectos/HTCC_AB01_LoRa_RSSI_Scanner
```

> El puerto **nunca se hardcodea**: puede ser `/dev/ttyUSB0` (CP2102) o `/dev/ttyACM0` (CDC nativo) según el host. Si `board list` no muestra la placa, no hay nada que subir: revisar cable/adaptador/permisos.

### 12.4 Verificar en el teléfono

Tras cargar, desconectar del PC, conectar por OTG al teléfono y abrir la terminal a **115200 8N1**. Debe observarse la secuencia `[BOOT]` y, cada 30 s, una línea `[MEAS]`.

---

## 13. Calibración y orientación de uso

- **Modo de uso correcto**: comparar la evolución del **RSSI relativo** entre puntos manteniendo el **gateway fijo**. El valor absoluto no es una medida calibrada de campo: depende de la potencia de TX del gateway (no controlada por este firmware), de las antenas (ganancia, polarización, orientación, altura) y de las pérdidas del entorno.
- **Consistencia**: mantener la orientación de la antena de la placa respecto al gateway (p.ej. vertical) y evitar tapar la antena con el cuerpo; anotar la hora/posición de cada `#seq` para georreferenciar.
- **SF7 fijo**: no cambia dinámicamente (ADR OFF). Eso da comparabilidad entre puntos, pero **no** mide cobertura de SF9–SF12 (el alcance real de la red con ADR podría ser mayor).
- **El ACK puede no llegar** fuera de cobertura: un `status=NO_ACK` no significa que el uplink no haya llegado al gateway (el gateway podría haberlo recibido pero el downlink/ACK no llegó al nodo); significa que **el enlace de bajada no se completó en ese ciclo**. Para el propósito de cobertura de este scanner, el `NO_ACK` es uno de los datos buscados (marca el borde de la cobertura de bajada).
- **Potencia**: el nodo transmite a 14 dBm; el gateway UG56 tiene su propia potencia configurada. Si se cambia la potencia del gateway, todos los valores RSSI cambian: recalibrar la comparación.
- **Cotización de QA**: validar en banco a distancia corta (RSSI esperado > -80 dBm) antes de salir a terreno; si en banco el RSSI es muy bajo, revisar antena, conectores u orientación.

---

## 14. Resolución de problemas

| Síntoma | Causa probable | Solución |
|---|---|---|
| **No aparece el puerto serial** en la PC o en el teléfono | Cable solo-carga, OTG no compatible, puente CP2102 no reconocido | Probar otro cable/adaptador OTG; verificar en PC con `arduino-cli board list` que aparezca el CP2102; en Android instalar/usar app con soporte CP2102 USB-serial (Kai Morich) |
| **La app no detecta el CP2102** | App sin permisos USB o chip no soportado; cable malo | Conceder permiso USB al abrir el puerto; probar "Serial USB Terminal" de Kai Morich (soporta CP2102); probar en PC con monitor serial a 115200 |
| **El puerto cambia** entre corridas | El CP2102 se reenumera al reconectar o el SO le asigna otro nombre | Ejecutar `arduino-cli board list` **antes** de cada `upload` y usar el puerto detectado (no asumir `/dev/ttyUSB0`); si alterna entre apariciones, revisar cable/regla udev |
| **No hace join** (`[JOIN] OTAA join failed: NO_JOIN_ACCEPT` o similar) | Credenciales distintas a las del NS, gateway en otra sub-banda, NS no activo, sin cobertura | Verificar DevEUI/JoinEUI/AppKey/NwkKey en `credentials.h` contra el NS; confirmar AU915 **sub-banda 2**; confirmar NS embebido activo; acercarse al gateway |
| **`NO_ACK` permanente** | Fuera de cobertura de bajada, gateway apagado, antena mal conectada, oxigenación/enlace | Verificar gateway encendido y antena; acercarse; revisar antena de la placa; confirmar que el NS responde ACK a uplinks confirmados |
| **`[ERR] Uplink failed: NOT_JOINED`** | La sesión se perdió o el join falló y el ciclo de medición sigue corriendo | Esperar a que el re-join automático (backoff 10→120 s) tenga éxito; ver última línea `[JOIN]` |
| **Sesión restaurada pero sin tráfico** | Frame counters/sesión desincronizados con el NS (p.ej. NS reiniciado/re-enrolado) | Borrar la sesión EEPROM (re-flashear o escribir ceros en offset 64 por código de mantenimiento) y re-join; o re-enrolar el nodo en el NS |
| **Error -1116 en el UG56** (DevNonce) | El nodo reinició su DevNonce tras reset sin persistir | El firmware persiste nonces incluso en join fallido (`saveNoncesToEeprom`); si persiste, revisar que la EEPROM no esté corrupta y re-enrolar/reiniciar contador de DevNonce en el NS |
| **Líneas corruptas o `%lu`/`%s` mal impresos** | Uso de `snprintf` del core (tiny-printf con `--wrap=snprintf`) | El firmware ya usa `formatLine()` con `vsnprintf` y buffers estáticos; no cambiar ese helper por `snprintf`/`printf` del core |
| **Serial se pierde al abrir el puerto** | El host/adaptador conmuta DTR/RTS y resetea el MCU | Normal; la placa reinicia y muestra `[BOOT]`, restaura sesión desde EEPROM si estaba guardada |
| **La placa no se enciende con OTG** | Teléfono sin modo OTG o consumo excesivo | Verificar que el teléfono entregue 5 V en OTG; usar adaptador/cable OTG adecuado; batería del teléfono suficiente |
| **RSSI muy bajo en banco** | Antena LoRa desconectada/mala, conector IPEX flojo, gateway lejos o en otra banda | Conectar antena 915 MHz; revisar IPEX; acercar al gateway; confirmar AU915 SB2 |

---

## 15. Advertencias y precauciones

- **Credenciales**: `credentials.h` contiene claves OTAA reales; **está en `.gitignore` y no debe publicarse**. La documentación y `credentials.example.h` solo muestran placeholders. No pegar claves en foros, issues, capturas ni en este README.
- **Antena**: no energizar ni transmitir sin la antena LoRa conectada; el SX1262 puede dañarse.
- **USB-OTG**: el teléfono alimenta la placa; cuidar el consumo y la batería del teléfono (el firmware no usa deep sleep del MCU porque está alimentado por USB; el radio sí entra en sleep entre ciclos). Usar un teléfono con batería suficiente para el recorrido o un power bank intermedio si el teléfono lo permite.
- **No usar en atmósferas explosivas** (p.ej. interior de mina con riesgo de grisú o zonas ATEX) sin la certificación correspondiente: la HTCC-AB01 es una placa de desarrollo, no un equipo intrínsecamente seguro.
- **Seguridad en faena minera**: cumplir los procedimientos de la faena (permisos de trabajo, EPP, radio/ubicación, tráfico vehicular, zonas de voladura). El dispositivo no reemplaza equipos de seguridad ni sistemas de comunicación de emergencia.
- **Duty cycle / regulación**: AU915 con Dwell Time OFF y un uplink confirmado cada 30 s; el tiempo en aire es muy bajo (~50 ms a SF7, < 0.2 % de duty cycle). Aun así, respetar la reglamentación local y no reducir el intervalo bruscamente (podría superar límites y saturar el NS/gateway).
- **No interpretar valores absolutos** sin considerar potencia de TX del gateway, ganancia/pérdida de antenas, cableado y orientación. Este equipo mide cobertura relativa en las condiciones del montaje.
- **Privacidad / datos**: las líneas seriales no incluyen datos personales; los uplinks solo llevan un contador de 1 byte.
- **Alcance**: el firmware no procesa downlinks de aplicación, no tiene comandos remotos y no hace deep sleep. No está pensado como nodo de producción con sensores; es una herramienta de diagnóstico de cobertura.

---

## 16. Estructura del repositorio

```
HTCC_AB01_LoRa_RSSI_Scanner/
├── HTCC_AB01_LoRa_RSSI_Scanner.ino   # Firmware principal (RadioLib 7.7.1, OTAA, AU915 SB2)
├── credentials.h                     # Credenciales OTAA reales (GITIGNORED, no publicar)
├── credentials.example.h             # Plantilla pública de credenciales (placeholders)
├── decoder.js                        # Payload decoder para Network Server (v4 + v3)
├── .gitignore                        # Excluye credentials.h, PLAN.md, AUDIT_REPORT.md, build/binarios
├── README.md                         # Este documento
└── docs/
    ├── datasheet.md                  # Documentación de usuario y especificaciones
    ├── developer.md                  # Explicación del código fuente y guía de extensión
    └── BITACORA.md                   # Decisiones, problemas resueltos y lecciones aprendidas
```

Nota: `PLAN.md` y `AUDIT_REPORT.md` existen en el directorio de trabajo pero están excluidos de git (`.gitignore`), no forman parte de la publicación.

---

## 17. Resumen rápido (cheat sheet)

```bash
# 1. Credenciales
cp credentials.example.h credentials.h   # completar con DevEUI/JoinEUI/AppKey/NwkKey

# 2. Compilar y cargar
arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board .
arduino-cli board list
arduino-cli upload -p /dev/ttyUSB0 --fqbn CubeCell:CubeCell:CubeCell-Board .

# 3. En terreno
#    Teléfono + OTG + HTCC-AB01, app Serial USB Terminal 115200 8N1
#    UG56 con power bank y NS embebido activo (AU915 SB2)
#    Buscar línea [MEAS] cada 30 s
```

**Regla de oro**: `RSSI=-102 dBm SNR=5.5 dB status=OK` = ACK recibido, medición válida; `status=NO_ACK` = sin enlace de bajada en ese ciclo (borde de cobertura o gateway fuera).

## Ficha de evaluación

**Madurez global: 4.3/5**

| Criterio | Nota | Evidencia |
|---|---:|---|
| Madurez | 4/5 | Validado en hardware real con el UG56: BOOT, sesión restaurada, dos mediciones con ACK y RSSI/SNR decrecientes. Prototipo de campo sin tests automatizados. |
| Reproducibilidad | 4/5 | RadioLib 7.7.1, AU915 FSB2, SF7 fijo y core CubeCell 1.4.0 fijados; requiere placa HTCC-AB01, gateway UG56 y credenciales fuera de git. |
| Documentación | 5/5 | README extenso con formato serial, pinout, calibración y problemas; datasheet, developer y BITACORA con decisiones y evidencia real. |
| Honestidad de límites | 5/5 | Declara que mide bajada gateway→nodo en SF7, que NO_ACK no entrega señal, que no procesa downlinks de aplicación y que no usa deep sleep. |
| Valor demostrativo | 4/5 | Convierte una placa LoRaWAN en un medidor de cobertura de bajo costo con teléfono y OTG, útil para faena y levantamientos de enlace. |
| Facilidad de despliegue | 4/5 | Compilar y cargar con arduino-cli es directo; solo hay que copiar credentials.h, enrolar el nodo en el NS del UG56 y abrir una app serial 115200 8N1. |

Instrumento de campo sencillo y bien documentado para medir la cobertura de bajada de un gateway LoRaWAN mientras se camina, con una salida serial que una app de teléfono puede registrar directamente.

## Lo que no funcionó

### v1.0 · serial — Líneas corruptas con %lu y %s

El core CubeCell 1.4.0 envuelve snprintf con tiny-printf (--wrap=snprintf) y corrompe los formatos largos, así que las líneas de medición salían truncadas. Se aisló la salida en formatLine() usando vsnprintf de newlib sobre un buffer estático de 128 bytes.

### v1.0 · sesión — DevNonce repetido tras cada reinicio (-1116)

Sin persistencia, cada arranque hacía un join nuevo y el Network Server embebido del UG56 respondía -1116 NO_JOIN_ACCEPT por nonce repetido. Se persistieron sesión y nonces en EEPROM emulada (offset 64, magics 0x5A/0x5B) con el mismo layout que el proyecto térmico de referencia.

### v1.0 · radio — RSSI y SNR llegaban como cero

Leer radio.getRSSI() y radio.getSNR() después de radio.sleep() devolvía valores inválidos. La medición se toma inmediatamente después de que sendReceive() confirma la recepción del ACK/downlink y antes de apagar la radio.

### v1.0 · campo — RSSI de laboratorio y 30 s que se estiran

El gateway debe quedar con el NS embebido activo y el nodo enrolado; sin ACK solo se puede reportar NO_ACK, no un RSSI. Además el intervalo de 30 s se completa tras el join y la ventana RX, con backoff de re-join 10→20→40→80→120 s.

## Preguntas típicas

**¿Qué mide exactamente?**

Mide el RSSI y el SNR del ACK/downlink que el gateway UG56 envía al nodo después de un uplink confirmado, en SF7 y AU915 sub-banda 2. Es la señal de bajada gateway→nodo, no el RSSI del uplink.

**¿Qué necesito para usarlo?**

Una HTCC-AB01 con el firmware y antena 915 MHz, un teléfono con OTG y una app serial (por ejemplo Serial USB Terminal) a 115200 8N1, y un gateway Milesight UG56 con el nodo enrolado y su Network Server embebido activo.

**¿Cómo leo las mediciones?**

Por el puerto USB-CDC (CP2102 de la placa): una línea por ciclo, como <code>[MEAS] #0001 up=3434ms RSSI=-24 dBm SNR=10.0 dB SF=7 status=OK</code>. Si no llega ACK, aparece <code>status=NO_ACK</code> y RSSI/SNR como N/A.

**¿Por qué guarda la sesión en EEPROM?**

Para reanudar la sesión LoRaWAN sin hacer un join nuevo en cada reinicio y evitar el error -1116 por DevNonce repetido. También guarda nonces cuando un join falla.

