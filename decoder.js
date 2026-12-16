/*
 * HTCC_AB01_LoRa_RSSI_Scanner - Payload Decoder (Milesight UG56 / ChirpStack v4)
 * ============================================================================
 * Uplink fPort 1, payload 1 byte: contador de mediciones (0..255, wrap).
 *   bytes[0] = measurement
 *
 * Incluye formato v4 (decodeUplink) y compatibilidad v3 (Decode).
 */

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
