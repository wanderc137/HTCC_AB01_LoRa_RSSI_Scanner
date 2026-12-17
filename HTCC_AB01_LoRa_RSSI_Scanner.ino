/*
 * HTCC_AB01_LoRa_RSSI_Scanner.ino — Medidor Portátil de Cobertura LoRaWAN v1.1
 * ============================================================================
 * Plataforma : Heltec CubeCell HTCC-AB01 (ASR6501 + SX1262, SiP)
 * Stack      : RadioLib 7.7.1 (LoRaWANNode, OTAA, Clase A)
 * Región     : AU915 sub-banda 2 (canales 8-15)
 * Gateway    : Milesight UG56 (Network Server embebido)
 * Serial     : 115200 8N1 (USB-UART CP2102 -> teléfono Android OTG)
 *
 * Ciclo cada 30 s (doble medición):
 *   1. Uplink CONFIRMADO fPort 1, payload 1 byte (contador de mediciones)
 *   2. Espera ACK/downlink (node.sendReceive)
 *   3. Si hay downlink (retorno > 0): lee radio.getRSSI()/getSNR()
 *      INMEDIATAMENTE (antes de radio.sleep()) -> porcentaje bajada
 *   4. Si el downlink es de aplicación fPort 2 (4 bytes), parsea el RSSI/SNR
 *      del uplink medido por el gateway -> porcentaje subida
 *   5. Imprime [NNN]:->XX%,<-YY% (o variantes N/A) y radio.sleep()
 *   6. Espera hasta completar 30 s (sin deep sleep del MCU)
 *
 * Persistencia de sesión (EEPROM emulada, offset 64):
 *   magic 0x5A 0x5B = join completo (nonces + session)
 *   magic 0x5B 0x00 = solo nonces (join fallido; DevNonce avanza)
 *   Guardado completo: tras join exitoso y cada 10 uplinks.
 *   Evita el error -1116 del UG56 por DevNonce reiniciado tras reset.
 *
 * SF7 fijo, ADR OFF, Dwell Time OFF, scanGuard = 200 ms.
 * ============================================================================
 */

#include <RadioLib.h>
#include <EEPROM.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "credentials.h"

/* Diagnóstico serial */
#define debug(fmt, ...) do { } while (0)   /* salida mínima: solo línea de medición */

/* ------------------------------------------------------------------ */
/* Constantes de configuración                                         */
/* ------------------------------------------------------------------ */
#define FW_VERSION              "1.1"
#define SERIAL_BAUD             115200
#define MEASURE_INTERVAL_MS     30000UL    /* 30 s entre mediciones */
#define JOIN_RETRY_BASE_MS      10000UL    /* backoff inicial 10 s */
#define JOIN_RETRY_MAX_MS       120000UL   /* backoff máximo 120 s */
#define RADIO_RETRY_MS          5000UL     /* reintento de init radio */

/* EEPROM emulada (2 filas de flash; el core admite hasta 768 B) */
#define EEPROM_SESSION_OFFSET   64
#define EEPROM_MAGIC_JOINED     0x5A       /* bloque con sesion completa */
#define EEPROM_MAGIC_NONCES     0x5B       /* bloque solo con nonces */
#define SESS_MARKER1            0x5B       /* segundo byte del bloque completo */
#define EEPROM_ARENA_SIZE       512

#define SESS_NONCES_OFF         (EEPROM_SESSION_OFFSET + 2)
#define SESS_SESSION_OFF        (SESS_NONCES_OFF + RADIOLIB_LORAWAN_NONCES_BUF_SIZE)

#if (SESS_SESSION_OFF + RADIOLIB_LORAWAN_SESSION_BUF_SIZE) > EEPROM_ARENA_SIZE
#error "Bloque de sesion no cabe en la EEPROM emulada"
#endif

/* Guardado periódico de sesión cada N uplinks exitosos */
#define SESS_SAVE_EVERY_UPLINKS 10

/* Radio / LoRaWAN */
#define RF_FREQUENCY            916100000  /* AU915 SB2 canal 9 (informativo) */
#define TX_OUTPUT_POWER         14         /* dBm */
#define SF_FIXED                7          /* SF7 fijo */
#define DR_SF7                  5          /* AU915: SF7/BW125 -> DR5 */
#define BANDWIDTH_HZ            125000
#define CODING_RATE_VAL         5          /* 4/5 */

#define UPLINK_FPORT            1
#define UPLINK_CONFIRMED        true

/* Downlink de aplicacion que devuelve el gateway con RSSI/SNR del uplink:
 * byte0 = eco del contador del uplink, byte1 = RSSI int8 (dBm),
 * bytes2-3 = SNR x10 int16 little-endian. */
#define DL_FPORT                2
#define DL_PAYLOAD_LEN          4

/* ------------------------------------------------------------------ */
/* Radio SX1262 en el SiP ASR6501 (pines internos, no reasignables)    */
/*   NSS=P4_3=35, DIO1=P4_6=38, RST=P5_7=47, BUSY=P4_7=39               */
/* ------------------------------------------------------------------ */
Module mod(35, 38, 47, 39);
SX1262 radio(&mod);

/* Región AU915, sub-banda 2 */
const LoRaWANBand_t Region = AU915;
const uint8_t subBand = 2;

LoRaWANNode node(&radio, &Region, subBand);

/* ------------------------------------------------------------------ */
/* Estado global (buffers estáticos: sin heap en loop)                 */
/* ------------------------------------------------------------------ */
static uint8_t  downlinkData[256];
static size_t   downlinkLen = 0;
static char     lineBuf[128];

static LoRaWANEvent_t eventDown;

static uint32_t gMeasCount = 0;            /* contador de mediciones */
static uint16_t gUplinksSinceSave = 0;     /* uplinks desde último guardado */

static uint32_t gNextMeasureAt = 0;        /* millis() próxima medición */
static uint32_t gNextJoinAt = 0;           /* millis() próximo intento join */
static uint32_t gJoinBackoffMs = JOIN_RETRY_BASE_MS;

/* ------------------------------------------------------------------ */
/* Traducción de códigos de error RadioLib                             */
/* ------------------------------------------------------------------ */
static const char* stateDecode(int16_t s)
{
    switch (s) {
        case RADIOLIB_ERR_NONE:                  return "OK";
        case RADIOLIB_ERR_CHIP_NOT_FOUND:        return "CHIP_NOT_FOUND";
        case RADIOLIB_ERR_PACKET_TOO_LONG:       return "PACKET_TOO_LONG";
        case RADIOLIB_ERR_RX_TIMEOUT:            return "RX_TIMEOUT";
        case RADIOLIB_ERR_MIC_MISMATCH:          return "MIC_MISMATCH";
        case RADIOLIB_ERR_NETWORK_NOT_JOINED:    return "NOT_JOINED";
        case RADIOLIB_ERR_NO_JOIN_ACCEPT:        return "NO_JOIN_ACCEPT";
        case RADIOLIB_ERR_CHECKSUM_MISMATCH:     return "CHECKSUM_MISMATCH";
        case RADIOLIB_ERR_NONCES_DISCARDED:      return "NONCES_DISCARDED";
        case RADIOLIB_ERR_SESSION_DISCARDED:     return "SESSION_DISCARDED";
        case RADIOLIB_LORAWAN_NEW_SESSION:       return "NEW_SESSION";
        case RADIOLIB_LORAWAN_SESSION_RESTORED:  return "SESSION_RESTORED";
        default:                                 return "UNKNOWN";
    }
}

/* ------------------------------------------------------------------ */
/* Persistencia de sesión LoRaWAN en EEPROM                            */
/* ------------------------------------------------------------------ */
static void saveNoncesToEeprom(void)
{
    uint8_t* nonces = node.getBufferNonces();
    if (nonces == NULL) return;

    /* Bloque "solo nonces": byte0 = 0x5B, byte1 = 0x00 */
    EEPROM.write(EEPROM_SESSION_OFFSET, EEPROM_MAGIC_NONCES);
    EEPROM.write(EEPROM_SESSION_OFFSET + 1, 0x00);
    for (uint16_t i = 0; i < RADIOLIB_LORAWAN_NONCES_BUF_SIZE; i++) {
        EEPROM.write(SESS_NONCES_OFF + i, nonces[i]);
    }
    EEPROM.commit();
    debug("[SESS] Nonces guardados en EEPROM (%u B)\r\n",
          (unsigned)RADIOLIB_LORAWAN_NONCES_BUF_SIZE);
}

static void saveSessionToEeprom(void)
{
    uint8_t* nonces  = node.getBufferNonces();
    uint8_t* session = node.getBufferSession();
    if (nonces == NULL || session == NULL) return;

    /* Bloque completo: byte0 = 0x5A, byte1 = 0x5B */
    EEPROM.write(EEPROM_SESSION_OFFSET, EEPROM_MAGIC_JOINED);
    EEPROM.write(EEPROM_SESSION_OFFSET + 1, SESS_MARKER1);
    for (uint16_t i = 0; i < RADIOLIB_LORAWAN_NONCES_BUF_SIZE; i++) {
        EEPROM.write(SESS_NONCES_OFF + i, nonces[i]);
    }
    for (uint16_t i = 0; i < RADIOLIB_LORAWAN_SESSION_BUF_SIZE; i++) {
        EEPROM.write(SESS_SESSION_OFF + i, session[i]);
    }
    EEPROM.commit();
    gUplinksSinceSave = 0;
    debug("[SESS] Sesion completa guardada en EEPROM (%u B)\r\n",
          (unsigned)(RADIOLIB_LORAWAN_NONCES_BUF_SIZE +
                     RADIOLIB_LORAWAN_SESSION_BUF_SIZE));
}

static void saveSessionThrottled(void)
{
    if (++gUplinksSinceSave >= SESS_SAVE_EVERY_UPLINKS) {
        saveSessionToEeprom();
    }
}

/* Carga el bloque de EEPROM en el nodo (llamar antes de activateOTAA).
 * Devuelve true si el bloque de sesión completa fue aceptado.            */
static bool loadSession(void)
{
    static uint8_t nonces[RADIOLIB_LORAWAN_NONCES_BUF_SIZE];
    static uint8_t session[RADIOLIB_LORAWAN_SESSION_BUF_SIZE];

    uint8_t m0 = EEPROM.read(EEPROM_SESSION_OFFSET);
    uint8_t m1 = EEPROM.read(EEPROM_SESSION_OFFSET + 1);

    if (m0 == EEPROM_MAGIC_JOINED && m1 == SESS_MARKER1) {
        /* Bloque de sesión completa */
        for (uint16_t i = 0; i < RADIOLIB_LORAWAN_NONCES_BUF_SIZE; i++) {
            nonces[i] = EEPROM.read(SESS_NONCES_OFF + i);
        }
        for (uint16_t i = 0; i < RADIOLIB_LORAWAN_SESSION_BUF_SIZE; i++) {
            session[i] = EEPROM.read(SESS_SESSION_OFF + i);
        }

        int16_t st = node.setBufferNonces(nonces);
        if (st != RADIOLIB_ERR_NONE) {
            debug("[SESS] setBufferNonces=%d (%s); se hara join nuevo\r\n",
                  st, stateDecode(st));
            return false;
        }
        st = node.setBufferSession(session);
        if (st != RADIOLIB_ERR_NONE) {
            debug("[SESS] setBufferSession=%d (%s); join nuevo\r\n",
                  st, stateDecode(st));
            /* nonces ya cargados: el próximo join conserva DevNonce */
            return false;
        }
        debug("[SESS] Bloque de sesion cargado; restaurando sin re-join...\r\n");
        return true;
    }

    if (m0 == EEPROM_MAGIC_NONCES && m1 == 0x00) {
        /* Bloque de solo nonces (join previo fallido) */
        for (uint16_t i = 0; i < RADIOLIB_LORAWAN_NONCES_BUF_SIZE; i++) {
            nonces[i] = EEPROM.read(SESS_NONCES_OFF + i);
        }
        int16_t st = node.setBufferNonces(nonces);
        debug("[SESS] Nonces restaurados (st=%d %s); requiere join\r\n",
              st, stateDecode(st));
        return false;
    }

    debug("[SESS] Sin bloque de sesion en EEPROM (primer arranque)\r\n");
    return false;
}

/* ------------------------------------------------------------------ */
/* Configuración del nodo tras activación/restauración                 */
/* ------------------------------------------------------------------ */
static void applyNodeConfig(void)
{
    node.setADR(false);
    node.setDwellTime(false);
    int16_t st = node.setDatarate(DR_SF7);
    debug("[CFG] ADR=OFF Dwell=OFF SF=%d (DR%d=%s) maxPayload=%u B\r\n",
          SF_FIXED, DR_SF7, stateDecode(st),
          (unsigned)node.getMaxPayloadLen());
}

/* ------------------------------------------------------------------ */
/* Join OTAA con backoff exponencial (10s -> 20s -> ... -> 120s max)    */
/* ------------------------------------------------------------------ */
static bool tryJoin(void)
{
    int16_t st = node.activateOTAA();

    if (st == RADIOLIB_LORAWAN_NEW_SESSION ||
        st == RADIOLIB_LORAWAN_SESSION_RESTORED) {
        applyNodeConfig();
        gJoinBackoffMs = JOIN_RETRY_BASE_MS;
        gNextJoinAt = 0;

        if (st == RADIOLIB_LORAWAN_SESSION_RESTORED) {
            debug("[BOOT] Session restored from EEPROM, DevAddr=0x%08X\r\n",
                  (unsigned)node.getDevAddr());
        } else {
            saveSessionToEeprom();
            debug("[JOIN] OTAA join OK, DevAddr=0x%08X\r\n",
                  (unsigned)node.getDevAddr());
        }
        return true;
    }

    /* Persistir nonces SIEMPRE: DevNonce debe avanzar aunque falle */
    saveNoncesToEeprom();

    uint32_t waitMs = gJoinBackoffMs;
    if (waitMs < JOIN_RETRY_BASE_MS) waitMs = JOIN_RETRY_BASE_MS;

    gNextJoinAt = millis() + waitMs;
    gJoinBackoffMs = (waitMs >= JOIN_RETRY_MAX_MS) ? JOIN_RETRY_MAX_MS
                                                   : waitMs * 2;
    if (gJoinBackoffMs > JOIN_RETRY_MAX_MS) gJoinBackoffMs = JOIN_RETRY_MAX_MS;

    debug("[JOIN] OTAA join failed: %s, retrying in %lus\r\n",
          stateDecode(st), (unsigned long)(waitMs / 1000));
    return false;
}

/* ------------------------------------------------------------------ */
/* Redondeo sin depender de printf flotante                            */
/* ------------------------------------------------------------------ */
static int roundToInt(float v)
{
    return (int)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

static int roundToTenths(float v)
{
    return (int)(v * 10.0f + (v >= 0.0f ? 0.5f : -0.5f));
}

/* ------------------------------------------------------------------ */
/* Impresión de líneas de medición [NNN]:->XX%,<-YY%                  */
/* ------------------------------------------------------------------ */
/* Formatea con vsnprintf de libc (newlib).
 * IMPORTANTE: el core CubeCell enlaza `--wrap=snprintf` a una implementación
 * tiny-printf que corrompe los formatos %lu/%s (verificado en campo). Por eso
 * se usa vsnprintf directo sobre el buffer estático, sin heap en loop. */
static int formatLine(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(lineBuf, sizeof(lineBuf), fmt, ap);
    va_end(ap);
    return n;
}

/* Nivel 0..100% de fuerza de la señal de bajada (gateway -> nodo).
 * 100% = -30 dBm o mejor; 0% = -123 dBm o peor (sensibilidad SF7 SX1262).
 * Aprox: 100% muy cerca, ~50% zona media, <20% cerca de perder enlace. */
static int rssiToLevel(int rssiDbm)
{
    if (rssiDbm >= -30)  return 100;
    if (rssiDbm <= -123) return 0;
    return ((rssiDbm + 123) * 100) / 93;
}

static void printMeasOk(uint32_t seq, int rssiDbm, bool haveCellToGw, int cellToGwLevel)
{
    int gwToCellLevel = rssiToLevel(rssiDbm);
    if (haveCellToGw) {
        formatLine("[%03lu]:->%d%%,<-%d%%\r\n",
                   (unsigned long)seq, gwToCellLevel, cellToGwLevel);
    } else {
        formatLine("[%03lu]:->%d%%,<-N/A\r\n",
                   (unsigned long)seq, gwToCellLevel);
    }
    Serial.print(lineBuf);
}

static void printMeasNoAck(uint32_t seq)
{
    formatLine("[%03lu]:->N/A,<-N/A\r\n",
               (unsigned long)seq);
    Serial.print(lineBuf);
}

/* ------------------------------------------------------------------ */
/* Ciclo de medición: uplink confirmado + lectura inmediata RSSI/SNR   */
/* ------------------------------------------------------------------ */
static void doMeasurement(void)
{
    gMeasCount++;

    uint8_t payload[1];
    payload[0] = (uint8_t)(gMeasCount & 0xFF);   /* contador, wrap 0..255 */

    /* Despertar el radio (estaba en sleep desde el ciclo anterior) */
    radio.standby();

    downlinkLen = sizeof(downlinkData);
    memset(&eventDown, 0, sizeof(eventDown));
    int16_t state = node.sendReceive(payload, sizeof(payload), UPLINK_FPORT,
                                     downlinkData, &downlinkLen,
                                     UPLINK_CONFIRMED, NULL, &eventDown);

    if (state > 0) {
        /* Downlink/ACK recibido: leer métricas PHY INMEDIATAMENTE,
         * antes de radio.sleep() (el RSSI real vive en la capa PHY). */
        float rssiF = radio.getRSSI();
        float snrF  = radio.getSNR();

        int rssiDbm   = roundToInt(rssiF);
        int snrTenths = roundToTenths(snrF);

        /* Si el gateway envio un downlink de aplicacion (fPort 2, 4 bytes),
         * interpretar el RSSI del uplink que el gateway midio. */
        bool haveCellToGw = false;
        int  cellToGwLevel = 0;
        if (downlinkLen >= DL_PAYLOAD_LEN && eventDown.fPort == DL_FPORT) {
            uint8_t echo   = downlinkData[0];
            int8_t  rssiGw = (int8_t)downlinkData[1];
            int16_t snr10  = (int16_t)((uint16_t)downlinkData[2] |
                                       ((uint16_t)downlinkData[3] << 8));
            (void)echo;   /* eco del contador del uplink (asociacion) */
            cellToGwLevel = rssiToLevel((int)rssiGw);
            haveCellToGw = true;
            debug("[DL] app fPort=%d len=%u echo=%u rssi=%d snr10=%d\r\n",
                  (int)eventDown.fPort, (unsigned)downlinkLen,
                  (unsigned)echo, (int)rssiGw, (int)snr10);
        }

        printMeasOk(gMeasCount, rssiDbm, haveCellToGw, cellToGwLevel);
        debug("[DL] ACK/downlink port=%d len=%u rxWin=%d\r\n",
              UPLINK_FPORT, (unsigned)downlinkLen, (int)state);
        saveSessionThrottled();
    } else if (state == RADIOLIB_ERR_NONE) {
        /* Uplink enviado sin downlink (sin ACK) */
        printMeasNoAck(gMeasCount);
        debug("[DL] No downlink received (ACK timeout)\r\n");
        saveSessionThrottled();
    } else {
        /* Error de transmisión/recepción */
        debug("[ERR] Uplink failed: %s\r\n", stateDecode(state));
    }

    radio.sleep();
}

/* ------------------------------------------------------------------ */
/* SETUP                                                               */
/* ------------------------------------------------------------------ */
void setup()
{
    Serial.begin(SERIAL_BAUD);
    delay(2000);   /* espera al monitor serial / host Android */

    debug("\r\n[BOOT] HTCC_AB01_LoRa_RSSI_Scanner v%s\r\n", FW_VERSION);
    debug("[BOOT] AU915 SB2 | SF%d fijo | ADR OFF | Dwell OFF | RadioLib\r\n",
          SF_FIXED);

    /* 1. Inicializar radio (reintento cada 5 s si falla) */
    int16_t state;
    while ((state = radio.begin()) != RADIOLIB_ERR_NONE) {
        debug("[ERR] Radio init failed: %d (%s)\r\n", state, stateDecode(state));
        delay(RADIO_RETRY_MS);
    }
    /* DIO2 como RF switch (ya lo aplica SX126x::begin() por defecto) */
    radio.setDio2AsRfSwitch(true);
    radio.setOutputPower(TX_OUTPUT_POWER);
    debug("[BOOT] Radio init OK\r\n");

    /* 2. Inicializar nodo LoRaWAN OTAA */
    while ((state = node.beginOTAA(joinEui, devEui, nwkKey, appKey))
           != RADIOLIB_ERR_NONE) {
        debug("[ERR] Node init failed: %d (%s)\r\n", state, stateDecode(state));
        delay(RADIO_RETRY_MS);
    }

    /* 3. scanGuard 200 ms (mitigación de timers) + configuración */
    node.scanGuard = 200;
    node.setADR(false);
    node.setDwellTime(false);

    /* 4. EEPROM: cargar sesión/nonces persistidos */
    EEPROM.begin(EEPROM_ARENA_SIZE);
    bool fullBlock = loadSession();
    debug("[SESS] bloque completo disponible=%s\r\n", fullBlock ? "SI" : "NO");

    /* 5. Activar sesión (restauración) o join OTAA inicial */
    tryJoin();

    gNextMeasureAt = millis();   /* primera medición de inmediato */

    debug("[BOOT] Ready, starting measurement cycle (%lu ms, fPort %d)\r\n",
          (unsigned long)MEASURE_INTERVAL_MS, UPLINK_FPORT);
    Serial.flush();
}

/* ------------------------------------------------------------------ */
/* LOOP                                                                */
/* ------------------------------------------------------------------ */
void loop()
{
    uint32_t now = millis();

    /* Re-join automático con backoff si no hay sesión activa */
    if (!node.isActivated()) {
        if ((int32_t)(now - gNextJoinAt) >= 0) {
            radio.standby();
            tryJoin();
            now = millis();
        }
    }

    /* Medición cada 30 s */
    if ((int32_t)(now - gNextMeasureAt) >= 0) {
        doMeasurement();

        gNextMeasureAt += MEASURE_INTERVAL_MS;
        if ((int32_t)(gNextMeasureAt - millis()) <= 0) {
            gNextMeasureAt = millis() + MEASURE_INTERVAL_MS;
        }
    }

    delay(20);
}
