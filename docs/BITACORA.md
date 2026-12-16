# Bitácora del proyecto — HTCC_AB01_LoRa_RSSI_Scanner

Registro de problemas encontrados, enfoques descartados, decisiones técnicas y lecciones aprendidas durante el desarrollo y auditoría del medidor portátil de cobertura LoRaWAN sobre Heltec CubeCell HTCC-AB01.

---

## 1. Problemas encontrados y cómo se resolvieron

### 1.1 Error **-1116** del Milesight UG56 por `DevNonce` reiniciado tras reset

- **Síntoma**: el nodo se une una vez, pero tras un reset (o corte de alimentación USB) el UG56 rechaza los nuevos joins con error -1116: el `DevNonce` vuelve a empezar y el servidor lo considera repetido (protección anti-replay).
- **Causa**: la sesión OTAA y el contador de nonces de RadioLib viven en RAM; tras reset se pierden y `activateOTAA()` arranca de nuevo desde el mismo valor.
- **Solución**: persistencia en EEPROM emulada en offset 64:
  - magic `0x5A 0x5B` = nonces + sesión completa; magic `0x5B 0x00` = solo nonces.
  - La sesión completa se guarda tras join exitoso y cada 10 uplinks (`saveSessionThrottled()`).
  - Los **nonces se guardan siempre que un join falla** (`saveNoncesToEeprom()`), de modo que el `DevNonce` avanza aunque el servidor no haya aceptado el join.
  - Al arrancar, `loadSession()` restaura y `activateOTAA()` devuelve `SESSION_RESTORED` sin re-join.
- **Estado**: resuelto y verificado en auditoría (sin incidencias).

### 1.2 Serial corrupto por `snprintf` del core CubeCell (`tiny-printf`)

- **Síntoma observado en campo**: las líneas `[MEAS]` con formatos `%lu` o `%s` salían corruptas/mal formateadas al usar `snprintf`/`Serial.printf` del core.
- **Causa**: el core CubeCell enlaza `--wrap=snprintf` a una implementación *tiny-printf* que no maneja correctamente `%lu`/`%s` (y tampoco `%f`).
- **Solución**:
  - `formatLine()` usa `vsnprintf()` de libc/newlib directamente sobre el buffer estático `lineBuf[128]`, y luego `Serial.print(lineBuf)`.
  - Los valores RSSI/SNR se redondean con `roundToInt()` / `roundToTenths()` a enteros y se imprimen con `%d`, sin `%f`.
- **Estado**: resuelto. **No reemplazar** este helper por `snprintf`/`printf` del core.

### 1.3 RSSI/SNR disponible solo inmediatamente tras la recepción

- **Causa**: `radio.getRSSI()`/`radio.getSNR()` leen registros de la capa PHY del SX1262; si se llama `radio.sleep()` (o se inicia otro ciclo) antes de leer, el valor se pierde o queda indefinido.
- **Solución**: en `doMeasurement()`, cuando `sendReceive() > 0`, se leen `getRSSI()` y `getSNR()` **inmediatamente** y recién después se llama `radio.sleep()`.

### 1.4 Bug de temporizadores ×100 del stack nativo CubeCell

- **Contexto**: proyecto de referencia con el SDK nativo documentó un problema de timers ×100 en el core CubeCell.
- **Solución**: aunque este firmware usa RadioLib, se fija `node.scanGuard = 200` como mitigación preventiva.

### 1.5 Join fallido bloqueaba la visibilidad del ciclo

- **Causa**: si no hay gateway o credenciales aún no reconocidas, un join síncrono en bucle impediría ver el estado.
- **Solución**: `tryJoin()` con **backoff exponencial** (10 → 20 → 40 → 80 → 120 s) no bloqueante vía `gNextJoinAt` en `loop()`. El ciclo de medición sigue corriendo y los errores se ven en el serial (`[ERR] Uplink failed: NOT_JOINED`), manteniendo al operador informado.

### 1.6 Inicialización de radio/node sin recuperación

- **Causa**: una falla transitoria de SPI/SX1262 dejaría el nodo muerto.
- **Solución**: `while` de reintento cada `RADIO_RETRY_MS` (5 s) en `setup()` tanto para `radio.begin()` como para `node.beginOTAA(...)`, con log del código de error traducido.

### 1.7 Drift en el intervalo de 30 s

- **Causa**: `delay(30000)` acumularía el tiempo de TX/RX y de ejecución.
- **Solución**: `gNextMeasureAt += MEASURE_INTERVAL_MS` con comparación `int32_t` tolerante a wrap de `millis()`, y resincronización si el ciclo se excedió (`gNextMeasureAt = millis() + MEASURE_INTERVAL_MS`).

---

## 2. Vías o enfoques descartados

| Enfoque | Por qué se descartó |
|---|---|
| **SDK nativo `LoRaWan_APP.h`** | No expone cómodamente los buffers de nonces/sesión para persistirlos en EEPROM, ni el manejo explícito de `setBufferSession`/`getRSSI` sobre `sendReceive()`. Se prefirió RadioLib 7.7.1 por control fino y portabilidad. |
| **Deep sleep del MCU** | La placa se alimenta por USB desde el teléfono y debe mantener el UART/CP2102 activo para que la app Android siga leyendo. El deep sleep cortaría el serial. Solo se duerme el radio (`radio.sleep()`). |
| **Uplink no confirmado + downlink periódico** | Sin uplink confirmado no hay garantía de ACK MAC en RX1; la medición necesita un downlink provocado por cada uplink. Con Clase A, el uplink confirmado es la forma más simple y determinista de forzar respuesta. |
| **ABP** | Se requería OTAA (identidad del nodo ya enrolada en el UG56, misma `credentials.h` del proyecto de referencia). ABP exige gestionar frame counters manualmente y no aporta ventaja aquí. |
| **ADR ON / SF adaptativo** | Para comparar cobertura punto a punto se necesita un enlace constante. SF fijo (SF7) y ADR OFF eliminan una variable; el objetivo es medir el borde de cobertura con SF7, no maximizar alcance. |
| **Payload con timestamp/sensores** | El objetivo es solo cobertura; payload mínimo de 1 byte reduce tiempo en aire y simplifica el decoder. |
| **`snprintf`/`printf` estándar del core** | Bug tiny-printf documentado (ver 1.2). |
| **`String` de Arduino** | Fragmentación de heap en un MCU de 16 KB; se usan buffers estáticos. |
| **`%f` en la salida serial** | No soportado por la librería de printf mínima del core; se evita con redondeo entero. |
| **Guardar sesión en cada uplink** | Desgaste innecesario de flash emulada; guardar cada 10 uplinks es suficiente para el frame counter sin sacrificar durabilidad. |
| **RSSI del gateway (uplink) en lugar del nodo** | El objetivo es un medidor portátil autónomo que muestre la cobertura en el propio teléfono sin depender de la UI del gateway; además mide el enlace de bajada que es el que se necesita para downlinks de Clase A. |
| **Leer `downlinkLen` desde el valor de retorno de `sendReceive()`** | `sendReceive()` devuelve el número de ventana RX (> 0), no la longitud del downlink; la longitud real llega por el puntero `&downlinkLen`. Usar el retorno como longitud fue un bug típico evitado en auditoría. |
| **`setTCXO()`** | La HTCC-AB01 usa cristal de 32 MHz integrado en el SiP, no TCXO. Llamarlo sería incorrecto. |

---

## 3. Decisiones técnicas y justificación

1. **RadioLib 7.7.1** y no versiones anteriores: `LoRaWANNode` maduro para ASR650x/SX1262, soporte AU915 sub-banda, `sendReceive()` con downlink y devolución de ventana RX.
2. **AU915 sub-banda 2 (canales 8–15)**: coincide con la configuración del Milesight UG56 en terreno (join 915.9/916.1/916.3 MHz). `RF_FREQUENCY = 916100000` se deja solo como referencia informativa del canal 9.
3. **DR5 = SF7/BW125/CR4/5**: data rate fijo para comparabilidad. `DR_SF7 = 5` es el índice correcto en AU915.
4. **TX 14 dBm**: valor conservador y compatible con la placa (sin PA externo) y con las pruebas previas del nodo en el UG56.
5. **`setDio2AsRfSwitch(true)`**: asegura la conmutación de antena TX/RX del SX1262 (en RadioLib 7.7.1 es redundante porque `begin()` ya lo hace, pero se deja explícito e inofensivo).
6. **Config duplicada en `setup()` y `applyNodeConfig()`**: `setADR(false)` y `setDwellTime(false)` se aplican antes del join y se re-aplican tras join/restauración. Es intencional y sin efecto adverso.
7. **Dwell Time OFF**: la sub-banda AU915 no requiere limitación de dwell para este uso y SF7 con payload de 1 byte ya tiene aire mínimo (~50 ms).
8. **`EEPROM.begin(512)` y `#error` de tamaño**: la EEPROM emulada del core admite hasta 768 B; se reservan 512 B y se valida en compilación que `SESS_SESSION_OFF + SESSION_BUF_SIZE` quepa. Offset 64 deja libre la zona baja usada por convenciones del core.
9. **Magics `0x5A`/`0x5B`**: dos bytes para distinguir tres estados (sesión completa / solo nonces / vacío) y detectar bloques corruptos o de versiones anteriores.
10. **Uplink confirmado, fPort 1, 1 byte contador**: el contador permite verificar en el NS que los uplinks llegan en orden y detectar huecos; el `wrap & 0xFF` evita crecer el payload.
11. **`decoder.js` con `decodeUplink` + `Decode`**: compatibilidad con ChirpStack v4/TTN v3 y ChirpStack v3 sin mantener dos archivos.
12. **Buffers estáticos**: `downlinkData[256]`, `lineBuf[128]` y arrays `static` en `loadSession()` (no en stack del loop) para minimizar uso de RAM y evitar heap.
13. **Sin parser de downlink**: superficie de ataque mínima; el único dato necesario del downlink es su llegada. Se documenta explícitamente que no hay comandos.
14. **`credentials.example.h` con guard `CREDENTIALS_H` compartido**: si alguien incluye ambos archivos por error, gana el primero; la plantilla usa ceros y `credentials.h` está en `.gitignore`.

---

## 4. Lecciones aprendidas (aplicables a futuros nodos)

1. **Persistir siempre los nonces antes de reintentar un join**: el `DevNonce` es estado crítico para servidores estrictos como el NS embebido del UG56. Un reset sin persistencia produce rechazos -1116 difíciles de diagnosticar.
2. **Leer RSSI/SNR antes de dormir el radio**: los registros PHY del SX1262 no sobreviven a `sleep()`. Hacerlo en la misma rama que detecta el downlink.
3. **Cuidado con las funciones `printf` del core CubeCell**: `--wrap=snprintf` a tiny-printf rompe `%lu`/`%s`. Usar `vsnprintf` directo a buffer estático y evitar `%f`.
4. **El retorno de `sendReceive()` no es la longitud del downlink**: es la ventana RX; la longitud se obtiene por el parámetro in/out (`downlinkLen` inicializado al tamaño del buffer).
5. **Persistencia de sesión + decodificador robusto**: `stateDecode()` hace los logs interpretables en campo sin necesidad de buscar códigos en la documentación de RadioLib.
6. **Diseñar para el modo de operación real**: al ser un equipo alimentado por USB desde un teléfono, **no** hay que obsesionarse con deep sleep; el cuello es el serial y el consumo del teléfono. En cambio el radio sí debe dormir entre ciclos.
7. **Comparabilidad de mediciones**: fijar SF, ADR OFF, dwell OFF y potencia; cualquier cambio en el gateway (potencia/antena) cambia los RSSI medidos y obliga a recalibrar la interpretación.
8. **No confundir `NO_ACK` con "uplink perdido"**: en Clase A, `NO_ACK` indica que no llegó downlink al nodo; el uplink pudo perfectamente haber sido recibido por el gateway. Para el scanner es el indicador de borde de cobertura de bajada.
9. **`gNextMeasureAt` con `int32_t`**: las restas con cast firmado resisten el wrap de `millis()` y evitan cuelgues a largo plazo.
10. **Prueba en banco antes de terreno**: con RSSI > -80 dBm se valida radio, antena, join y ACK en minutos; ahorra horas de diagnóstico en faena.
11. **Seguridad desde el diseño**: claves reales solo en `credentials.h` gitignored, plantilla con ceros y documentación con placeholders; sin comandos downlink que amplíen la superficie de ataque.
12. **No transmitir sin antena** y verificar conector IPEX: causa frecuente de RSSI anómalamente bajo o daño del SX1262.

---

## 5. Verificación y estado final

- **Auditoría**: `AUDIT_REPORT.md` — 42 ítems evaluados, 0 incidencias, resultado **APROBADO**.
- **Métricas estimadas**: RAM ~3072/16384 B (19 %), Flash ~70000/131072 B (53 %).
- **Compilación**: `arduino-cli compile --fqbn CubeCell:CubeCell:CubeCell-Board` (core CubeCell 1.4.0, RadioLib 7.7.1).
- **Pruebas funcionales definidas en PLAN.md**: join inicial, medición con ACK (`status=OK`), medición sin ACK (`status=NO_ACK`), restauración de sesión tras reset, estabilidad serial 10 min, manejo de join fallido con backoff.
- **Pendiente/campo**: calibrar orientación de antena y documentar valores típicos por zona con el UG56 real en la faena.
