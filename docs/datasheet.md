# Datasheet — HTCC_AB01_LoRa_RSSI_Scanner

**Documentación de usuario del medidor portátil de cobertura LoRaWAN**  
Plataforma: Heltec CubeCell HTCC-AB01 · Gateway: Milesight UG56 (NS embebido) · Región: AU915 Sub-banda 2 · Versión firmware: 1.0

---

## 1. Descripción general

El **HTCC_AB01_LoRa_RSSI_Scanner** es un nodo LoRaWAN que funciona como **sonda de cobertura**. Cada 30 segundos transmite un uplink confirmado al gateway Milesight UG56 y, cuando recibe el ACK (downlink de Clase A) en la ventana RX1/RX2, mide la calidad del enlace de bajada:

- **RSSI** en dBm (`radio.getRSSI()`)
- **SNR** en dB (`radio.getSNR()`)

El resultado se imprime por el **puerto serial USB** (115200 8N1) en formato ASCII legible. El operador conecta la placa a un **teléfono Android por USB-OTG** (el teléfono alimenta la placa y ejecuta una app de terminal serial) y recorre la faena con el gateway portátil alimentado por power bank.

No requiere internet: el **Network Server embebido del UG56** atiende el join OTAA y responde los ACK.

---

## 2. Especificaciones técnicas

### 2.1 Placa y radio

| Parámetro | Valor |
|---|---|
| Placa | Heltec CubeCell **HTCC-AB01** |
| SiP | ASR6501 (MCU Cortex-M0+ + radio Semtech **SX1262**) |
| Memoria | 16 KB SRAM · 128 KB Flash |
| Alimentación | 5 V USB (teléfono OTG / PC) → regulador interno 3.3 V |
| USB-UART | Puente **CP2102** (VID/PID Silicon Labs) |
| Serial | **115200 baud, 8N1**, sin flow control |
| Antena | 915 MHz (IPEX/u.FL según variante), obligatoria |
| Pines radio internos | NSS=GPIO35, DIO1=GPIO38, RST=GPIO47, BUSY=GPIO39; SCK/MOSI/MISO SPI interno; DIO2 como RF switch |
| GPIO externos | No usados |

### 2.2 LoRaWAN

| Parámetro | Valor |
|---|---|
| Stack | **RadioLib 7.7.1** (`LoRaWANNode`, `SX1262`) |
| Región | **AU915**, sub-banda **2** (canales 8–15) |
| Frecuencias de join | 915.9 / 916.1 / 916.3 MHz |
| Activación | **OTAA** (LoRaWAN 1.0.x, AppKey = NwkKey) |
| Clase | **A** |
| Data rate | **DR5 = SF7 / BW125 kHz / CR4/5** (fijo) |
| Potencia TX | **14 dBm** |
| ADR | **OFF** (`setADR(false)`) |
| Dwell Time | **OFF** (`setDwellTime(false)`) |
| `scanGuard` | 200 ms |
| Intervalo de medición | **30 000 ms** |
| fPort uplink | **1** |
| Payload uplink | **1 byte** (contador `gMeasCount & 0xFF`, wrap 255→0) |
| Uplink confirmado | Sí (`UPLINK_CONFIRMED = true`) |
| Downlink | ACK MAC (sin payload) o downlink de aplicación (no procesado) |
| Persistencia | EEPROM emulada, offset 64, magics `0x5A`/`0x5B` (nonces + sesión) |

### 2.3 Consumo y ciclo

- Radio en `sleep()` entre mediciones; MCU activo (sin deep sleep) para mantener el serial USB hacia el teléfono.
- Tiempo en aire aproximado del uplink: ~50 ms (SF7, BW125, CR4/5, payload de 1 byte + cabeceras); con intervalo de 30 s representa < 0.2 % de duty cycle.
- Primera medición inmediata tras el arranque/join; siguientes cada 30 s.

---

## 3. Librerías y entorno

| Componente | Versión | Ubicación típica | Notas |
|---|---|---|---|
| `arduino-cli` | 1.5.x (probado 1.5.2-rc.1) | `~/.local/bin/arduino-cli` | Ya en PATH |
| Core **CubeCell** | **1.4.0** | `~/.arduino15` | FQBN `CubeCell:CubeCell:CubeCell-Board` |
| Librería **RadioLib** | **7.7.1** | `~/Arduino/libraries/RadioLib` | Obligatoria; no usar versiones < 7.7.1 |
| `EEPROM.h` | incluida en el core | — | EEPROM emulada en flash (hasta 768 B) |
| App Android | — | Play Store | "Serial USB Terminal" (Kai Morich) u otra con soporte CP2102 |

Instalación de librerías (solo si el entorno no las tiene; en este equipo ya están instaladas — **no instalar sin autorización**):

```bash
# Core CubeCell (requiere board_manager.additional_urls del paquete CubeCell)
arduino-cli core install CubeCell:CubeCell

# RadioLib 7.7.1
arduino-cli lib install "RadioLib@7.7.1"
```

Verificar versiones instaladas:

```bash
arduino-cli core list
arduino-cli lib list | grep -i radiolib
```

> El firmware **no** usa `LoRaWan_APP.h` (SDK nativo), ni sensores externos. Solo `RadioLib.h`, `EEPROM.h`, `stdarg.h`, `stdio.h` y `credentials.h`.

---

## 4. Instalación paso a paso

### 4.1 Credenciales

1. Copiar la plantilla:
   ```bash
   cp credentials.example.h credentials.h
   ```
2. Editar `credentials.h` con los valores reales del nodo (registrados en el NS del UG56):
   - `joinEui` (AppEUI), `devEui`: 64 bits big-endian.
   - `appKey`, `nwkKey`: 16 bytes; en LoRaWAN 1.0.x **son iguales**.
3. **No versionar** `credentials.h` (ya está en `.gitignore`).

### 4.2 Compilar y cargar

```bash
# Compilar
arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board \
  /home/jma/Documents/Proyects/OpenCode/AG.CreadorContenido/proyectos/HTCC_AB01_LoRa_RSSI_Scanner

# Detectar puerto
arduino-cli board list

# Cargar (usar el puerto detectado)
arduino-cli upload -p /dev/ttyUSB0 --fqbn CubeCell:CubeCell:CubeCell-Board \
  /home/jma/Documents/Proyects/OpenCode/AG.CreadorContenido/proyectos/HTCC_AB01_LoRa_RSSI_Scanner
```

Referencia de recursos (auditoría): ~53 % Flash (~70 KB / 128 KB) y ~19 % RAM (~3 KB / 16 KB).

---

## 5. Configuración del Network Server

### 5.1 Milesight UG56 (NS embebido)

1. Encender el UG56 con power bank y antena; esperar arranque.
2. Acceder a la interfaz web del UG56 → sección **Network Server** (verificar que esté habilitado el NS embebido).
3. Crear/editar **Device Profile**:
   - Region: **AU915**; sub-banda **2** (canales 8–15).
   - LoRaWAN version: **1.0.x**.
   - Activation: **OTAA**; Class: **A**.
4. **Add Device**:
   - DevEUI, JoinEUI/AppEUI, AppKey/NwkKey (los mismos del `credentials.h`).
   - Asociar al Device Profile anterior.
5. **Payload codec**: Device Profile → Codec → Custom JavaScript → pegar el contenido de `decoder.js` → guardar.
6. Probar el decoder con `bytes = [1]`, fPort `1` → `{"measurement":1}`.

### 5.2 ChirpStack v4 / TTN v3 (alternativa)

El decoder incluido expone `decodeUplink(input)` (formato v4/TTN) y `Decode(fPort, bytes)` (ChirpStack v3). El procedimiento es el mismo: Device Profile AU915 sub-banda 2, OTAA 1.0.x, pegar `decoder.js` en el codec personalizado.

### 5.3 Verificación de que el nodo mide

- En el NS debe verse el uplink del nodo con fPort 1 y contador creciente cada 30 s.
- En el serial del nodo debe verse `[MEAS] … status=OK` con `[DL] ACK/downlink port=1 len=0 rxWin=1`.

---

## 6. Uso en terreno

1. Gateway UG56 encendido con power bank, NS embebido activo, antena conectada.
2. HTCC-AB01 con antena LoRa → adaptador OTG → teléfono Android.
3. Abrir "Serial USB Terminal" (Kai Morich), conceder permiso USB, seleccionar **CP2102**, velocidad **115200 8N1**.
4. Pulsar **RST** si no aparecen líneas. Esperados: `[BOOT]`, `[JOIN] OTAA join OK` o `[BOOT] Session restored from EEPROM`, `[CFG]`, `[BOOT] Ready`.
5. Cada ~30 s aparece una línea `[MEAS]`:
   ```
   [MEAS] #0001 up=3120ms RSSI=-102 dBm SNR=5.5 dB SF=7 status=OK
   ```
   o
   ```
   [MEAS] #0002 up=33125ms RSSI=N/A SNR=N/A SF=7 status=NO_ACK
   ```
6. Caminar manteniendo el gateway fijo y registrar posición + número de secuencia + RSSI/SNR.
7. Interpretar con la tabla de la sección 8.

---

## 7. Referencia de salida serial

| Línea | Significado |
|---|---|
| `[BOOT] HTCC_AB01_LoRa_RSSI_Scanner v1.0` | Arranque del firmware |
| `[BOOT] AU915 SB2 \| SF7 fijo \| ADR OFF \| Dwell OFF \| RadioLib` | Configuración fija |
| `[BOOT] Radio init OK` | SX1262 inicializado |
| `[BOOT] Session restored from EEPROM, DevAddr=0x…` | Sesión restaurada de EEPROM |
| `[BOOT] Ready, starting measurement cycle (30000 ms, fPort 1)` | Listo para medir |
| `[JOIN] OTAA join OK, DevAddr=0x…` | Join exitoso |
| `[JOIN] OTAA join failed: <motivo>, retrying in <n>s` | Join fallido; backoff exponencial 10→20→40→80→120 s |
| `[CFG] ADR=OFF Dwell=OFF SF=7 (DR5=OK) maxPayload=<n> B` | Config aplicada |
| `[SESS] …` | Estado de carga/guardado en EEPROM |
| `[MEAS] #NNNN up=<ms>ms RSSI=… SNR=… SF=7 status=OK` | Medición válida (con ACK) |
| `[MEAS] #NNNN up=<ms>ms RSSI=N/A SNR=N/A SF=7 status=NO_ACK` | Uplink sin downlink |
| `[DL] ACK/downlink port=1 len=<n> rxWin=<1\|2>` | Downlink recibido en ventana RX |
| `[DL] No downlink received (ACK timeout)` | Timeout de ACK |
| `[ERR] Radio init failed: <code>` | Reintento cada 5 s |
| `[ERR] Node init failed: <code>` | Error en `beginOTAA`; reintento cada 5 s |
| `[ERR] Uplink failed: <motivo>` | Error de TX/RX del ciclo |

### 7.1 Códigos de error (`stateDecode`)

`OK`, `CHIP_NOT_FOUND`, `PACKET_TOO_LONG`, `RX_TIMEOUT`, `MIC_MISMATCH`, `NOT_JOINED`, `NO_JOIN_ACCEPT`, `CHECKSUM_MISMATCH`, `NONCES_DISCARDED`, `SESSION_DISCARDED`, `NEW_SESSION`, `SESSION_RESTORED`, `UNKNOWN`.

---

## 8. Interpretación de cobertura

### RSSI (downlink, gateway → nodo)

| RSSI | Nivel | Comentario |
|---|---|---|
| > -90 dBm | Excelente | Cerca del gateway |
| -90 a -100 dBm | Bueno | Cobertura cómoda |
| -100 a -110 dBm | Regular | Cobertura útil |
| -110 a -120 dBm | Débil | Marginal, aparecen `NO_ACK` |
| -120 a -125 dBm | Muy débil | Límite de sensibilidad SF7 |
| < -125 dBm | Sin cobertura | No hay demodulación de downlink |

### SNR

| SNR | Nivel |
|---|---|
| > 5 dB | Excelente |
| 0 a 5 dB | Bueno |
| -5 a 0 dB | Marginal |
| -7.5 a -5 dB | Débil (cerca del límite SF7) |
| < -7.5 dB | No demodula |

Valores orientativos: dependen de la potencia y antena del gateway, orientación y entorno. Usar el equipo para **comparación relativa** con gateway fijo, no como referencia absoluta.

---

## 9. Solución de problemas

| Problema | Causa | Solución |
|---|---|---|
| No hay salida serial | Puerto incorrecto, app sin permiso USB, cable de solo carga | Probar `arduino-cli board list` en PC; usar cable/OTG con datos; conceder permiso USB en la app |
| App Android no ve el CP2102 | App sin soporte CP2102 o chip no enumerado | Usar "Serial USB Terminal" de Kai Morich; probar otro OTG |
| **Join fallido -1116** (UG56 rechaza DevNonce) | DevNonce reiniciado tras reset sin persistencia | El firmware guarda nonces en EEPROM incluso si el join falla y guarda la sesión completa tras join OK y cada 10 uplinks. Si persiste: re-enrolar/reiniciar DevNonce en el UG56 y verificar que la EEPROM no esté corrupta |
| Join fallido `NO_JOIN_ACCEPT` | Credenciales diferentes, sub-banda incorrecta, NS apagado | Revisar `credentials.h` vs NS; gateway en AU915 **sub-banda 2**; NS embebido activo; acercarse |
| Sin uplink (`NOT_JOINED`) | Sin sesión activa; join en curso | Esperar re-join con backoff (10–120 s); revisar logs `[JOIN]` |
| Downlink no llega (`NO_ACK` constante) | Fuera de cobertura, gateway lejos/apagado, antena desconectada | Acercarse; verificar gateway y antena; confirmar NS responde ACK |
| Sesión restaurada y NS no acepta | Frame counters desincronizados (NS reiniciado/re-enrolado) | Reiniciar enrolamiento en NS; borrar bloque EEPROM (offset 64) y re-join |
| Serial corrupto (`%lu`, `%s` rotos) | Bug tiny-printf del core (`--wrap=snprintf`) | El firmware usa `formatLine()` con `vsnprintf` sobre buffer estático; no reemplazar por `snprintf`/`printf` |
| La placa resetea al abrir el puerto | Conmutación DTR/RTS del host | Normal; vuelve a mostrar `[BOOT]` y restaura sesión |

---

## 10. Compatibilidad con placas LoRaWAN

| Placa | MCU/Radio | ¿Compatible tal cual? | Notas |
|---|---|---|---|
| **Heltec CubeCell HTCC-AB01** | ASR6501 + SX1262 | **Sí** (objetivo) | `Module mod(35, 38, 47, 39)`, core CubeCell 1.4.0, RadioLib 7.7.1, EEPROM emulada |
| Heltec CubeCell HTCC-AB02 / AB02A | ASR6501 + SX1262 | Sí, con verificación de pines | Mismo SiP; ajustar `Module` si cambia el mapeo; antena integrada/externa |
| Heltec CubeCell HTCC-AB01 con pantalla OLED | ASR6501 + SX1262 | Sí | Sin cambios si se ignora la pantalla |
| LilyGO TTGO T-Beam (ESP32 + SX1276/SX1262) | ESP32 + SX127x/SX1262 | **No directo** | Requiere cambiar `Module` (pines radio), `radio` (SX1276 vs SX1262), core ESP32, EEPROM a Preferences/NVS y revisar 3.3 V/RF switch |
| ESP32 + SX1262 genéricos | ESP32 | No directo | Cambiar pines `Module`, core y persistencia; RadioLib es el mismo |
| Placas ASR6502 (CubeCell 1/2 W) | ASR6502 + SX1262 | Parcial | Revisar pines y mapa de canales; RadioLib soporta ASR650x con `Module` correcto |

Regla general: el código de LoRaWAN (OTAA, sendReceive, decoder, EEPROM layout) es portable; lo específico de placa es el `Module(...)` del radio, la inicialización y la persistencia del core.

---

## 11. Advertencias

- No transmitir sin antena LoRa conectada.
- No exponer `credentials.h` (claves reales). Usar solo `credentials.example.h` como plantilla.
- El firmware no hace deep sleep del MCU: requiere alimentación USB continua durante la operación (teléfono/OTG). El radio sí duerme entre ciclos.
- No usar este equipo en atmósferas explosivas sin certificación adecuada; es hardware de desarrollo.
- Cumplir las normas de seguridad de la faena (EPP, permisos de trabajo, control de tránsito) y la reglamentación de uso del espectro AU915.
- Los valores RSSI/SNR son relativos al montaje (potencia del gateway, antenas, orientación). No son una calibración absoluta de cobertura.

---

## 12. Referencias

- Heltec CubeCell HTCC-AB01 — documentación de placa y core CubeCell 1.4.0.
- Semtech SX1262 datasheet (sensibilidad, RSSI/SNR).
- RadioLib 7.7.1 — `LoRaWANNode`, `SX1262`, `AU915`.
- Milesight UG56 — gateway con Network Server embebido.
- ChirpStack v4 / TTN v3 — formatos de payload codec (`decodeUplink`).
