# Bitácora — HTCC_AB01_LoRa_RSSI_Scanner

Registro de decisiones, tropiezos y verificaciones del medidor portátil de cobertura LoRaWAN.

## 1. Objetivo y contexto

- Medir cobertura LoRaWAN caminando una faena minera.
- Un compañero lleva el gateway **Milesight UG56** con power bank y su Network Server embebido.
- El usuario camina con una **Heltec CubeCell HTCC-AB01** conectada por USB-OTG a un teléfono Android, que la alimenta y lee el serial.
- La placa debe reportar la intensidad de señal cada 30 s por el puerto serial a 115200 8N1.

## 2. Primera versión (v1.0): medición de bajada

### Decisiones

- **AU915 sub-banda 2**, **OTAA**, **Clase A**, **SF7 fijo (DR5)**, **ADR OFF**, dwell time OFF, TX 14 dBm.
- **RadioLib 7.7.1** con `LoRaWANNode` y `SX1262`.
- Uplink **confirmado** cada 30 s en `fPort 1` con payload de 1 byte (contador) para obtener un ACK/downlink y medir el RSSI/SNR de recepción del nodo.
- Lectura de `radio.getRSSI()` y `radio.getSNR()` **inmediatamente** al volver de `node.sendReceive()` y antes de `radio.sleep()`.
- Sin deep sleep del MCU: la placa se alimenta por USB y el puerto serial debe permanecer estable.
- Sesión y nonces persistidos en EEPROM emulada (offset 64, magics `0x5A`/`0x5B`, layout compatible con `HTCC_AB01_AMG8833_Thermal`).

### Tropiezos y correcciones

1. **Serial corrupto con `%lu` y `%s`**: el core CubeCell 1.4.0 envuelve `snprintf` con tiny-printf (`--wrap=snprintf`). Se reemplazó por `formatLine()` con `vsnprintf` de newlib sobre un buffer estático de 128 bytes.
2. **Error `-1116` del UG56 (DevNonce repetido)**: al reiniciar sin persistencia se repetía el join. Se guardaron sesión y nonces en EEPROM; los nonces se guardan incluso cuando un join falla y la sesión tras join exitoso y cada 10 uplinks.
3. **RSSI/SNR inválidos tras `radio.sleep()`**: se leen antes de dormir la radio, justo al recibir el ACK.
4. **Reintentos y backoff**: re-join OTAA con backoff 10→20→40→80→120 s; reintento de `radio.begin()`/`beginOTAA()` cada 5 s; `scanGuard = 200`.

### Verificación v1.0

- Compilación y carga con `arduino-cli` FQBN `CubeCell:CubeCell:CubeCell-Board` por `/dev/ttyUSB0`; imagen ~86 KB.
- Se enroló el nodo en el NS embebido del UG56 y se verificó sesión restaurada tras reinicio y mediciones con ACK.
- La salida de campo se simplificó posteriormente: los logs de arranque y diagnóstico quedaron silenciados (`debug()` no-op) para entregar solo una línea por medición.

## 3. Segunda versión (v1.1): doble medición

### Necesidad

El usuario pidió medir también la señal del sentido inverso: ver en el teléfono algo como `[001]:->100%,<-94%`, donde `->` es gateway→CubeCell y `<-` es CubeCell→gateway. El ACK estándar de LoRaWAN no transporta el RSSI con que el gateway recibió el uplink, así que no basta con el firmware del nodo.

### Solución implementada

- Se habilitó **Node-RED 3.0.2** en el UG56 (puerto 1880) con el plugin Milesight (`LoRa Input`, `LoRa Output`).
- Flujo `RSSI Scanner bidireccional`:
  1. `LoRa Input` recibe los uplinks del NS embebido (MQTT interno).
  2. Una función filtra el DevEUI del nodo y `fport == 1`, extrae `rssi`/`snr` del uplink y arma un payload de 4 bytes:
     - byte 0: eco del contador del uplink;
     - byte 1: RSSI del uplink (`int8`, dBm);
     - bytes 2–3: SNR×10 (`int16` little-endian).
  3. `LoRa Output` encola ese payload como downlink de aplicación en `fPort 2`, `confirmed: false`.
- Firmware:
  - Constantes `DL_FPORT = 2`, `DL_PAYLOAD_LEN = 4`.
  - Llama `sendReceive(..., &eventDown)` y, si el downlink recibido es `fPort 2` con al menos 4 bytes, parsea RSSI/SNR del uplink.
  - Calcula porcentajes con `rssiToLevel()` (100% ≥ -30 dBm; 0% ≤ -123 dBm; lineal entre ambos).
  - Formato final pedido por el usuario: `[%03lu]:->%d%%,<-%d%%\r\n`; variantes `<-N/A` y `->N/A`.
  - La versión actual muestra `->` con el RSSI del downlink/ACK medido por el nodo y `<-` con el RSSI del uplink que devuelve Node-RED.

### Tropiezos y decisiones de v1.1

- **Intentar obtener el RSSI del uplink desde el ACK**: descartado; el ACK MAC no lleva métricas de recepción del gateway. Fue necesario un downlink de aplicación y una integración (Node-RED) en el gateway.
- **Retardo de un ciclo**: el nodo Clase A solo abre RX tras su uplink; el downlink de aplicación que arma Node-RED puede llegar en el mismo ciclo o en el siguiente. Se documenta que `<-` normalmente corresponde al uplink anterior y se incluye el eco del contador para trazabilidad.
- **Formato serial**: se probaron versiones más largas (`#0002 ->100% <-100%` y `FUERZA`); el usuario prefirió la línea corta `[001]:->100%,<-94%`, que es la que quedó en el firmware y en la documentación.
- **Logs**: se mantuvo `debug()` como no-op para que la app serial muestre solo una línea por ciclo.

### Verificación v1.1

- Se verificó el flujo en el gateway y se capturaron líneas reales por serial, por ejemplo `[002]:->100%,<-87%` (y previamente `[002]:->100%,<-100%`, `[003]:->100%,<-100%`).
- Se probó el comportamiento con gateway reiniciado y placa conectada al teléfono; el NS embebido y Node-RED levantan con el gateway y el nodo restaura su sesión desde EEPROM.
- Con el gateway activo y el flujo desplegado, el nodo muestra ambos porcentajes; si no llega ACK, `[NNN]:->N/A,<-N/A`; si llega ACK pero no el downlink de aplicación, `<-N/A`.

## 4. Límites y trabajo pendiente

- La escala de porcentaje es lineal y aproximada sobre RSSI (-30 a -123 dBm), no una medición calibrada en dBm/dB.
- `->` depende de recibir ACK/downlink; sin ACK no hay señal que medir.
- `<-` depende de Node-RED y del downlink de aplicación `fPort 2`; hay retardo típico de un ciclo.
- El firmware no valida el eco del contador contra el uplink actual; el eco viaja en el payload para trazabilidad.
- SF7 fijo y ADR OFF hacen las mediciones comparables en el borde, pero no representan el comportamiento adaptativo de la red.
- No hay OTA ni configuración por serial; cambios de formato de downlink requieren actualizar firmware y flujo Node-RED.
- Pendiente: pruebas de recorrido extensas con registro sistemático y, si se necesita, línea de diagnóstico opcional con RSSI/SNR crudos.

