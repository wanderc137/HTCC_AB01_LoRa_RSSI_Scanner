# HTCC_AB01_LoRa_RSSI_Scanner

**Medidor portátil de cobertura LoRaWAN bidireccional** basado en **Heltec CubeCell HTCC-AB01** (ASR6501 + SX1262) con **RadioLib 7.7.1**, región **AU915 sub-banda 2**, activación **OTAA**, **Clase A** y **SF7 fijo**.

Cada 30 s envía un uplink confirmado al gateway **Milesight UG56** (con su Network Server embebido). El nodo mide el RSSI/SNR del ACK/downlink que recibe y, mediante un flujo **Node-RED** en el gateway, recibe en un downlink de aplicación el RSSI/SNR con que el gateway escuchó su uplink. El resultado se imprime por el puerto USB-serial a **115200 8N1** para leerse desde un teléfono Android con USB-OTG o desde Cutecom en un PC:

```text
[001]:->100%,<-94%
[002]:->100%,<-87%
[003]:->N/A,<-N/A
```

Donde `->` es la señal **gateway → CubeCell** y `<-` es la señal **CubeCell → gateway**.

---

## 1. Qué hace

- Convierte una placa **Heltec CubeCell HTCC-AB01** en un instrumento de campo para caminar una faena minera y medir cobertura LoRaWAN.
- No lleva sensores: el dato es la calidad del enlace de radio en ambos sentidos.
- El gateway lo lleva un compañero con un power bank; el usuario camina con la placa conectada al teléfono por USB-OTG.
- El teléfono alimenta la placa y lee el puerto serial virtual del **CP2102** a 115200 8N1.
- El firmware mantiene la sesión LoRaWAN en EEPROM emulada para no repetir el join tras cada reinicio.
- La salida serial es mínima y estable: **una sola línea por medición**, sin logs de arranque en la versión de campo.

---

## 2. Cómo funciona la doble medición

Cada ciclo de **30 s** sigue esta secuencia:

1. El nodo envía un **uplink confirmado** en `fPort 1`, con un payload de 1 byte que contiene el contador de mediciones (`gMeasCount & 0xFF`).
2. El Network Server embebido del UG56 responde con el **ACK** de capa MAC en la ventana RX de Clase A. Un flujo **Node-RED** dentro del gateway escucha los uplinks con el nodo `LoRa Input` y, si el DevEUI y el fPort coinciden, encola un **downlink de aplicación** en `fPort 2` con 4 bytes: eco del contador, RSSI del uplink como `int8`, y SNR×10 como `int16` little-endian.
3. Al recibir el ACK/downlink, RadioLib retorna de `sendReceive()`. El firmware lee **inmediatamente** `radio.getRSSI()` y `radio.getSNR()` antes de `radio.sleep()` y convierte el RSSI de bajada a porcentaje (`->`).
4. Si el downlink recibido es de aplicación (`fPort 2`, 4 bytes), parsea el RSSI con que el gateway escuchó el uplink y lo convierte a porcentaje (`<-`). El downlink de aplicación puede llegar en el mismo ciclo o en el siguiente: por eso `<-` normalmente corresponde al **uplink anterior** (retardo de un ciclo). El byte de eco queda como trazabilidad; el firmware actual muestra el RSSI del último downlink de aplicación recibido.
5. Imprime una línea `[NNN]:->XX%,<-YY%` y apaga la radio. El MCU no entra en deep sleep porque la placa se alimenta por USB y debe mantener vivo el puerto serial.

> El ACK estándar de LoRaWAN **no transporta** el RSSI del uplink. Para mostrar `<-` es necesario que el gateway/Network Server mida el uplink (lo ve en `Packets`) y lo devuelva en un downlink de aplicación. Ese es el papel del flujo Node-RED incluido en `gateway/node-red-flow.example.json`.

---

## 3. Hardware y especificaciones

| Elemento | Especificación |
|---|---|
| Placa | Heltec CubeCell **HTCC-AB01** |
| MCU + radio | **ASR6501** + **Semtech SX1262** en SiP |
| Memoria | 16 KB SRAM, 128 KB Flash |
| Alimentación | USB 5 V desde teléfono con OTG o PC (regulador interno a 3.3 V) |
| USB-UART | Puente **CP2102**; puerto serial virtual en el host |
| Banda | **AU915**, sub-banda 2 (canales 8–15) |
| Stack | **RadioLib 7.7.1** (`LoRaWANNode`, `LoRaWANEvent_t`, `SX1262`) |
| Datos radio | OTAA, Clase A, **SF7 fijo / BW125 / CR4/5 (DR5)**, TX 14 dBm, ADR OFF, Dwell Time OFF |
| Gateway probado | **Milesight UG56** con Network Server embebido, AU915, Node-RED 3.0.2 y plugin Milesight LoRa |
| Serial | **115200 8N1**, sin control de flujo |
| Antena | Externa 915 MHz en el conector IPEX de la placa; nunca energizar sin antena |

---

## 4. Salida serial y escala

A 115200 8N1, el firmware imprime una línea cada 30 segundos:

```text
[001]:->100%,<-94%
[002]:->100%,<-87%
[003]:->N/A,<-N/A
[004]:->100%,<-N/A
```

| Línea | Significado |
|---|---|
| `[NNN]` | Contador de mediciones con 3 dígitos y ceros a la izquierda; se reinicia al reiniciar la placa. |
| `->XX%` | Porcentaje de señal **del downlink/ACK recibido por el nodo** (gateway → CubeCell), medido por el nodo con `radio.getRSSI()`. |
| `<-YY%` | Porcentaje de señal **del uplink medido por el gateway** (CubeCell → gateway), devuelto por Node-RED en el downlink de aplicación `fPort 2`. Corresponde normalmente al uplink anterior. |
| `->N/A` | No llegó ACK/downlink al nodo (o falló la transmisión); sin ACK no se puede medir la bajada. |
| `<-N/A` | Llegó ACK pero no un downlink de aplicación `fPort 2` (por ejemplo, Node-RED detenido o flujo sin desplegar). El nodo sigue midiendo `->`. |

**Escala de porcentaje**: es una aproximación lineal del RSSI, no un valor en dBm:

- `100%` = **-30 dBm o mejor**
- `0%` = **-123 dBm o peor** (sensibilidad de referencia del SX1262 en SF7)
- Para valores intermedios: `((RSSI + 123) * 100) / 93`

Los valores crudos de RSSI/SNR (dBm/dB) se pueden consultar en la página **Packets** del Network Server del UG56 o por su API. El serial entrega porcentajes para que la lectura de campo sea simple.

---

## 5. Gateway UG56 y flujo Node-RED

El gateway debe tener:

- Network Server embebido activo y el nodo **enrolado** con el mismo DevEUI/JoinEUI/AppKey de `credentials.h`.
- Región **AU915**, sub-banda 2, perfil de dispositivo compatible (probado con `ClassA-OTAA-SF7`), `fPort 1` para el uplink.
- **Node-RED habilitado** (puerto 1880) con el plugin **Milesight** que aporta los nodos `LoRa Input` y `LoRa Output`.
- Flujo importado desde `gateway/node-red-flow.example.json`: `LoRa Input (NS embebido)` → función `Filtrar DevEUI + armar 4 bytes` → `LoRa Output (fPort 2, unconfirmed)`. Reemplazar el DevEUI de ejemplo `0102030405060708` por el DevEUI real del nodo y desplegar.

El bloque de función del flujo es:

```js
const DEVEUI = '0102030405060708';  // reemplazar por el DevEUI real
if (!msg || String(msg.deveui || '').toUpperCase() !== DEVEUI) return null;
if (Number(msg.fport) !== 1) return null;
let rssi = Number(msg.rssi);
let snr = Number(msg.snr);
if (!isFinite(rssi)) rssi = -128;
if (!isFinite(snr)) snr = 0;
rssi = Math.max(-128, Math.min(127, Math.round(rssi)));
let snr10 = Math.max(-32768, Math.min(32767, Math.round(snr * 10)));
let p = msg.payload;
let buf = Buffer.isBuffer(p) ? p : Buffer.from(String(p || ''), 'base64');
let counter = buf.length > 0 ? buf[0] : (Number(msg.fcnt) & 0xff);
let out = Buffer.alloc(4);
out.writeUInt8(counter & 0xff, 0);
out.writeInt8(rssi, 1);
out.writeInt16LE(snr10, 2);
msg.payload = out.toString('hex');
return msg;
```

Payload del downlink de aplicación (`fPort 2`, 4 bytes):

| Byte | Campo | Formato |
|---|---|---|
| 0 | Eco del contador del uplink | `uint8` |
| 1 | RSSI del uplink medido por el gateway | `int8` (dBm) |
| 2–3 | SNR del uplink × 10 | `int16` little-endian |

Sin el flujo Node-RED, el nodo seguirá mostrando `->XX%` mientras haya ACK, pero `<-` aparecerá como `N/A`.

> Las credenciales reales del gateway y del nodo (`credentials.h`, claves, contraseñas) no se incluyen en el repositorio.

---

## 6. Compilar y cargar

Requisitos: core **CubeCell 1.4.0** y librería **RadioLib 7.7.1**, `arduino-cli` y la placa por USB. Copiar `credentials.example.h` a `credentials.h` y completar las credenciales reales (archivo ignorado por git).

```bash
arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board .
arduino-cli board list
arduino-cli upload -p /dev/ttyUSB0 --fqbn CubeCell:CubeCell:CubeCell-Board .
```

Si Cutecom está abierto sobre el puerto, cerrarlo antes de cargar firmware. El firmware actual ocupa unos **84 980 bytes** (64% de la flash de programa).

---

## 7. Operación en campo

1. Encender el gateway UG56 con su power bank y esperar 1–2 minutos a que levante el Network Server y Node-RED. Verificar que la web del gateway responda y que el nodo esté enrolado.
2. Conectar la antena 915 MHz a la CubeCell y alimentarla desde el teléfono con un cable USB de datos y adaptador OTG.
3. Abrir una app de terminal serial en el teléfono (recomendada: **Serial USB Terminal** de Kai Morich; alternativa en PC: **Cutecom**) a **115200 8N1**, sin control de flujo.
4. Caminar con el teléfono y la placa; cada 30 s aparecerá una línea `[NNN]:->XX%,<-YY%`.
5. Registrar o fotografiar las líneas junto con la posición/recorrido. El contador `[NNN]` permite ordenar la secuencia; se reinicia si se reinicia la placa.

No hace falta una ronda adicional para medir la señal de bajada: cada `->XX%` ya corresponde al ACK/downlink de ese ciclo. Para la subida, `<-YY%` es el RSSI con que el gateway escuchó el uplink anterior; que haya ACK confirma además que el uplink de ese ciclo llegó.

---

## 8. Calibración y límites

- El porcentaje es una **escala lineal aproximada de RSSI** entre -30 y -123 dBm; no sustituye una medición de potencia calibrada.
- `->` mide el enlace **gateway → CubeCell** (downlink/ACK) en SF7 fijo.
- `<-` mide el enlace **CubeCell → gateway** (uplink) según el RSSI reportado por el gateway; llega con **un ciclo de retardo** respecto del uplink que lo originó.
- Si no llega ACK, la línea muestra `->N/A,<-N/A`; con error de transmisión se silencia la línea (el log de diagnóstico está desactivado en la versión de campo).
- Si Node-RED no está activo, `<-` queda en `N/A`; el nodo puede seguir recibiendo ACK y mostrando `->`.
- La sesión y los nonces se guardan en EEPROM emulada (offset 64, magics `0x5A`/`0x5B`), tras el join y cada 10 uplinks. Esto evita el error `-1116` del UG56 por DevNonce repetido.
- El firmware usa SF7 fijo y ADR OFF a propósito: sirve para comparar cobertura en el borde con una condición radio constante. No adapta el data rate.
- No usa deep sleep del MCU porque la placa se alimenta por USB y el puerto serial debe permanecer estable.
- No hay parser de comandos por serial ni OTA; la configuración se cambia recompilando.
- El ejemplo Node-RED usa `fPort 2` y payload de 4 bytes; si se cambia el formato del downlink, actualizar firmware y flujo a la vez.

---

## 9. Solución de problemas

| Síntoma | Causa probable | Acción |
|---|---|---|
| `[001]:->N/A,<-N/A` repetido | Gateway apagado, NS embebido sin levantar, nodo no enrolado o sin antena | Esperar arranque del UG56, revisar que el nodo esté enrolado con el DevEUI correcto y la antena conectada. |
| `->XX%` válido pero `<-N/A` | Node-RED deshabilitado, flujo no desplegado, DevEUI equivocado o downlink fPort 2 no llega | Abrir Node-RED del gateway, revisar que el flujo esté desplegado y que el DevEUI del nodo coincida. |
| `<-YY%` con valores raros o siempre bajos | Interferencia, lejanía, antena deficiente o desadaptada | Acercarse al gateway para verificar y revisar antena/cable; recordar que `<-` corresponde al uplink anterior. |
| No aparece nada en el serial | Puerto incorrecto, Cutecom abierto en otro baudios o cable sin datos | Verificar `/dev/ttyUSB0` (o el que liste `arduino-cli board list`), 115200 8N1 y que el cable USB tenga datos. |
| Líneas truncadas o caracteres raros | Bug de tiny-printf del core CubeCell 1.4.0 si se usa `snprintf` directo | Usar la versión actual que formatea con `formatLine()` y `vsnprintf` de newlib. |
| Error `-1116` DevNonce repetido | EEPROM de sesión borrada o firmware antiguo sin persistencia | Usar el firmware actual; la sesión/nonces se guardan tras join y cada 10 uplinks (y los nonces tras join fallido). |
| El gateway no acepta el join | Región/sub-banda, credenciales o perfil de dispositivo distintos | Confirmar AU915 sub-banda 2, OTAA, DevEUI/JoinEUI/AppKey y perfil `ClassA-OTAA-SF7`. |

---

## 10. Estructura del repositorio

```text
HTCC_AB01_LoRa_RSSI_Scanner.ino      Firmware Arduino (doble medición)
credentials.example.h                Plantilla de credenciales (sin claves reales)
decoder.js                           Decoder de payload de ejemplo para ChirpStack/TTN
gateway/node-red-flow.example.json   Flujo Node-RED del UG56 (DevEUI de ejemplo)
docs/
  index.html                         Landing GitHub Pages
  datasheet.md                       Manual de operación
  developer.md                       Guía de código
  BITACORA.md                        Decisiones y pruebas
  assets/                            Diagramas, estilos y community.js
  rec/                               Reproductor asciinema
README.md
```

`credentials.h`, `PLAN.md`, `AUDIT_REPORT.md` y los artefactos de compilación no se publican (ver `.gitignore`).

---

## 11. Seguridad y credenciales

- No commitear `credentials.h`, contraseñas del gateway, tokens de Node-RED ni claves de sesión.
- El flujo de ejemplo usa un DevEUI ficticio; el flujo real se configura en el gateway fuera del repositorio.
- El repositorio es material de campo y demostración: revisar los límites de cobertura antes de usarlo como base de una decisión operativa.

---

## 12. Documentación

- [Manual de operación (datasheet)](docs/datasheet.md)
- [Guía de desarrollador](docs/developer.md)
- [Bitácora de decisiones y pruebas](docs/BITACORA.md)
- [Página del proyecto](https://wanderc137.github.io/HTCC_AB01_LoRa_RSSI_Scanner/)

---

## Ficha de evaluación

| Criterio | Nota | Evidencia |
|---|---:|---|
| Madurez | 4/5 | Validado en hardware real con el UG56 y doble medición; se capturaron líneas como `[002]:->100%,<-87%`. Prototipo de campo sin tests automatizados. |
| Reproducibilidad | 4/5 | RadioLib 7.7.1, AU915 FSB2, SF7 fijo y core CubeCell 1.4.0 fijados; requiere placa HTCC-AB01, gateway UG56 y credenciales fuera de git. |
| Documentación | 5/5 | README, datasheet, guía de código, bitácora, diagramas y ejemplo de flujo Node-RED. |
| Honestidad de límites | 5/5 | Declara la escala aproximada de RSSI, el retardo de un ciclo en `<-`, el requisito de Node-RED/fPort 2, la dependencia del ACK y la ausencia de deep sleep. |
| Valor demostrativo | 4/5 | Convierte una placa LoRaWAN en un medidor de cobertura de bajo costo con teléfono y OTG, con medición en ambos sentidos. |
| Facilidad de despliegue | 4/5 | Compilar y cargar con arduino-cli es directo; además hay que importar el flujo Node-RED y enrolar el nodo en el NS del UG56. |

**Madurez global: 4.3/5.**

---

## Lo que no funcionó

- **Serial con `%lu` y `%s` corrupto (v1.0)**: el core CubeCell 1.4.0 envuelve `snprintf` con tiny-printf (`--wrap=snprintf`) y corrompía los formatos largos. Se aisló la salida en `formatLine()` usando `vsnprintf` de newlib sobre un buffer estático de 128 bytes.
- **DevNonce repetido tras cada reinicio (-1116) (v1.0)**: sin persistencia cada arranque hacía un join nuevo y el UG56 respondía `-1116 NO_JOIN_ACCEPT`. Se guardaron sesión y nonces en EEPROM emulada (offset 64, magics `0x5A`/`0x5B`) con el mismo layout del proyecto térmico de referencia.
- **RSSI/SNR inválidos después de `radio.sleep()` (v1.0)**: leer `getRSSI()`/`getSNR()` tras dormir la radio devolvía valores inutilizables. La lectura se hace inmediatamente al volver de `sendReceive()` y antes de `radio.sleep()`.
- **El ACK estándar no trae el RSSI del uplink (v1.1)**: intentar medir `<-` desde el ACK MAC es imposible porque la confirmación no transporta las métricas de recepción del gateway. Se resolvió con un flujo Node-RED en el UG56 que encola un downlink de aplicación `fPort 2` con eco del contador, RSSI `int8` y SNR×10 `int16` LE. El retardo de un ciclo queda documentado: `<-` corresponde al uplink anterior.

---

## Preguntas típicas

**¿Qué mide exactamente?**

Mide el RSSI de los dos sentidos del enlace LoRaWAN en SF7 y AU915 sub-banda 2. `->` es el ACK/downlink que el gateway UG56 envía al nodo (gateway→CubeCell), leído por el nodo; `<-` es el RSSI con que el gateway escuchó el uplink del nodo (CubeCell→gateway), devuelto por un flujo Node-RED en un downlink de aplicación. Ambos se muestran como porcentaje lineal aproximado.

**¿Qué necesito para usarlo?**

Una HTCC-AB01 con firmware, antena 915 MHz y `credentials.h`, un teléfono con OTG y app serial (por ejemplo Serial USB Terminal) a 115200 8N1, y un gateway Milesight UG56 con Network Server embebido activo, el nodo enrolado y Node-RED habilitado con el flujo incluido en `gateway/node-red-flow.example.json`.

**¿Cómo leo las mediciones?**

Por el puerto USB-CDC (CP2102 de la placa) a 115200 8N1: una línea por ciclo, como `[001]:->100%,<-94%`. Si no llega ACK verás `[002]:->N/A,<-N/A`; si llega ACK pero no el downlink de aplicación, `[003]:->100%,<-N/A`.

**¿Por qué `<-` a veces parece atrasado un ciclo?**

Porque el RSSI del uplink lo mide el gateway y Node-RED lo devuelve en un downlink de aplicación que el nodo recibe en la ventana RX del mismo ciclo o del siguiente. El firmware muestra el RSSI del último downlink de aplicación recibido, que normalmente corresponde al uplink anterior; el byte de eco queda en el payload para trazabilidad.

**¿Por qué guarda la sesión en EEPROM?**

Para reanudar la sesión LoRaWAN sin hacer un join nuevo en cada reinicio y evitar el error -1116 por DevNonce repetido. También guarda nonces cuando un join falla.

**¿Sirve para cualquier gateway?**

Está pensado y probado con el Milesight UG56 y su Network Server embebido en AU915 FSB2. Otro gateway requiere enrolar el nodo, la misma región y una integración equivalente que devuelva el RSSI del uplink en un downlink de aplicación.

---

## Licencia

MIT © 2026 wanderc137

