# HTCC_AB01_LoRa_RSSI_Scanner — Manual de operación

**Medidor portátil de cobertura LoRaWAN bidireccional** sobre Heltec CubeCell HTCC-AB01, gateway Milesight UG56 y teléfono Android por USB-OTG.

## 1. Resumen

El firmware envía un uplink LoRaWAN confirmado cada 30 s y muestra por el serial USB:

```text
[001]:->100%,<-94%
[002]:->100%,<-87%
[003]:->N/A,<-N/A
```

- `->` = señal **gateway → CubeCell** (RSSI del ACK/downlink, medido por el nodo).
- `<-` = señal **CubeCell → gateway** (RSSI del uplink medido por el gateway y devuelto en un downlink de aplicación `fPort 2` mediante Node-RED).
- Cada valor es un porcentaje lineal aproximado del RSSI; no es un valor en dBm.

## 2. Hardware y conexiones

| Elemento | Detalle |
|---|---|
| Placa | Heltec CubeCell HTCC-AB01 (ASR6501 + SX1262) |
| Antena | Externa 915 MHz en conector IPEX; conectar **antes** de energizar |
| USB | Puerto USB de la placa → cable de datos → adaptador OTG → teléfono, o USB del PC |
| Serial | CP2102 de la placa, **115200 8N1**, sin control de flujo |
| Alimentación | 5 V por USB (teléfono/PC); no requiere batería |
| Gateway | Milesight UG56 con Network Server embebido y Node-RED, alimentado con power bank |
| Pines | No se usan GPIO externos; toda la interacción es por USB-serial y radio LoRa |

El pinout y las conexiones de campo están en [`assets/pinout.svg`](assets/pinout.svg). El teléfono o PC solo debe abrir el puerto serial de la placa; el firmware se carga por el mismo puerto con `arduino-cli`.

## 3. Instalación y puesta en marcha

### 3.1 Placa

1. Copiar `credentials.example.h` a `credentials.h` y completar DevEUI, JoinEUI, NwkKey y AppKey reales del nodo.
2. Compilar y subir:

```bash
arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board .
arduino-cli board list
arduino-cli upload -p /dev/ttyUSB0 --fqbn CubeCell:CubeCell:CubeCell-Board .
```

3. Cerrar Cutecom u otro programa que esté usando el puerto antes de subir firmware. El sketch actual ocupa unos 84 980 bytes (64% de la flash de programa).

### 3.2 Gateway Milesight UG56

1. Conectar el UG56 a la red y acceder a su interfaz de administración (por defecto `192.168.2.2`).
2. Activar el Network Server embebido y enrolar el nodo con el **mismo DevEUI, JoinEUI y AppKey** de `credentials.h`.
3. Configurar región **AU915 sub-banda 2** y un perfil de dispositivo compatible (probado: `ClassA-OTAA-SF7`). El uplink usa `fPort 1`.
4. Habilitar **Node-RED** (puerto 1880) e importar `gateway/node-red-flow.example.json` en el editor de flujos. Reemplazar el DevEUI de ejemplo `0102030405060708` por el DevEUI real del nodo y desplegar el flujo.
5. Verificar en Network Server → Packets que llegan uplinks `UpCnf` del nodo y que el flujo genera un downlink en `fPort 2`.

El flujo Node-RED tiene tres nodos: `LoRa Input (NS embebido)` → función que filtra DevEUI y fPort 1 y arma el payload → `LoRa Output (fPort 2, unconfirmed)`. El downlink de aplicación tiene 4 bytes:

| Byte | Contenido |
|---|---|
| 0 | Eco del contador del uplink (`uint8`) |
| 1 | RSSI del uplink medido por el gateway (`int8`, dBm) |
| 2–3 | SNR del uplink × 10 (`int16` little-endian) |

Si Node-RED no está habilitado o el flujo no está desplegado, el nodo puede seguir recibiendo ACK y mostrando `->`, pero `<-` quedará en `N/A`.

## 4. Uso en campo

1. Encender el gateway con el power bank; esperar 1–2 minutos a que levanten el Network Server y Node-RED. Confirmar que la página del gateway responde.
2. Conectar la antena a la HTCC-AB01 y alimentarla desde el teléfono por USB-OTG (o desde el PC con Cutecom para pruebas).
3. Abrir una app serial a **115200 8N1**: en Android, por ejemplo **Serial USB Terminal** (Kai Morich); en PC, **Cutecom** seleccionando el puerto `/dev/ttyUSB0` o equivalente.
4. Caminar con el teléfono y la placa. Cada 30 s se imprimirá una línea `[NNN]:->XX%,<-YY%`.
5. Anotar o guardar las líneas con la posición del recorrido. El contador `[NNN]` se reinicia cuando se reinicia la placa.

La primera medición aparece a los pocos segundos del arranque si la sesión se restauró desde EEPROM; si hay que hacer join OTAA, se espera a que termine. El intervalo de 30 s se mantiene entre ciclos, descontando el tiempo de radio.

## 5. Interpretación de la salida

| Campo | Rango | Significado |
|---|---|---|
| `[NNN]` | 001… | Número de medición con ceros a la izquierda; reinicia al boot. |
| `->XX%` | 0–100 o N/A | Downlink/ACK recibido por el nodo (gateway → CubeCell). |
| `<-YY%` | 0–100 o N/A | Uplink medido por el gateway (CubeCell → gateway), vía Node-RED fPort 2. |

### Escala de porcentaje

- `100%` = RSSI **≥ -30 dBm**
- `0%` = RSSI **≤ -123 dBm**
- Valores intermedios: `((RSSI + 123) * 100) / 93`

Es una escala práctica para comparar puntos de un recorrido y detectar el borde de cobertura, no una medida calibrada de potencia. Los RSSI/SNR crudos del uplink se ven en Packets del gateway y en la API del Network Server; el serial prioriza simplicidad.

### Casos con N/A

- `->N/A`: no llegó ACK/downlink (gateway apagado, nodo no enrolado, sin cobertura, error de transmisión). Sin ACK no hay señal de bajada que medir.
- `<-N/A`: llegó ACK pero no un downlink de aplicación `fPort 2` en ese ciclo; puede ser el primer ciclo tras arrancar, Node-RED detenido, flujo sin desplegar, DevEUI distinto o downlink aún en cola.
- `->N/A,<-N/A`: no hubo ACK; tampoco se puede cerrar la medición de subida de ese ciclo.

### Sobre el retardo de `<-`

El RSSI del uplink lo mide el gateway y Node-RED lo devuelve en un downlink de aplicación. El nodo abre recepción solo después de transmitir (Clase A), así que ese downlink puede llegar en la ventana RX del mismo ciclo o del siguiente. Por eso `<-` normalmente describe el uplink **anterior**; el eco del contador viaja en el byte 0 para trazabilidad. El firmware muestra el RSSI del último downlink de aplicación recibido.

## 6. Calibración y ajustes

- La constante `MEASURE_INTERVAL_MS` (30000 ms) define el intervalo de medición.
- El region/sub-banda y el SF se configuran en el sketch (`AU915`, `subBand = 2`, SF7 fijo, ADR OFF, dwell OFF).
- La escala de porcentaje está en `rssiToLevel()`: si se cambia el rango de -30/-123 dBm hay que actualizar ambos extremos y documentarlo.
- El fPort del downlink de aplicación es `DL_FPORT` (2) y el largo esperado es `DL_PAYLOAD_LEN` (4). Si se modifica, actualizar el flujo Node-RED y el sketch a la vez.
- La sesión y los nonces se guardan en EEPROM emulada en el offset 64 con magics `0x5A`/`0x5B`; no hace falta borrarla en operación normal. Si se re-enrola el nodo o cambian credenciales, revisar la sesión antes de volver a campo.
- El log de depuración está desactivado (`debug()` es no-op) para que el serial muestre solo las líneas de medición. Para diagnóstico avanzado se puede reactivar en el código y recompilar.

## 7. Advertencias

- **No energizar la placa sin la antena de 915 MHz conectada.**
- No superar la alimentación USB especificada de la placa; usar un cable de datos y un adaptador OTG en buen estado.
- La medición es de cobertura relativa en SF7 fijo con un gateway y una antena dados; cambios de antena, altura, obstáculos o interferencia cambian los valores.
- La señal puede no ser simétrica: `->` y `<-` miden sentidos distintos y no deben promediarse como si fueran el mismo enlace.
- No se publican credenciales reales en repositorios ni capturas; `credentials.h` está ignorado por git.
- El proyecto no implementa OTA, configuración por serial ni gestión de batería; está pensado para alimentación USB y operación de campo simple.

## 8. Diagnóstico rápido

| Problema | Revisar |
|---|---|
| No hay líneas en el serial | Puerto correcto, 115200 8N1, Cutecom no bloqueando el puerto, cable con datos |
| `->N/A` persistente | Gateway encendido, NS activo, nodo enrolado, AU915 FSB2, antena, cercanía |
| `<-N/A` con `->` válido | Node-RED habilitado, flujo desplegado, DevEUI del flujo igual al nodo, fPort 2 |
| Líneas corruptas | Usar firmware actual con `formatLine()`; no reemplazar por `snprintf` directo en core CubeCell 1.4.0 |
| Join falla con `-1116` | Revisar persistencia EEPROM de sesión/nonces; confirmar credenciales y que el nodo esté enrolado |
| Gateway no responde en red | Alimentación del power bank, cable de red, IP `192.168.2.2`, esperar arranque completo |

## 9. Documentación relacionada

- [README del proyecto](../README.md)
- [Guía de desarrollador](developer.md)
- [Bitácora](BITACORA.md)
- [Flujo Node-RED de ejemplo](../gateway/node-red-flow.example.json)

