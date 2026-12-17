# rec/ — video explicativo

Este directorio contiene el video asciinema de **Escáner de cobertura LoRaWAN** y el reproductor
que se usa en la página del proyecto.

- `HTCC_AB01_LoRa_RSSI_Scanner.cast`: grabación original (asciicast v2).
- `HTCC_AB01_LoRa_RSSI_Scanner.cast.js`: los eventos embebidos y `REC_META` para el reproductor inline.
- `player.js` / `player.css`: reproductor reutilizable.

Duración: 1:48. El guion resume el problema, el hardware, la doble medición
(uplink fPort 1 + downlink de aplicación fPort 2 generado por Node-RED en el
UG56), el firmware, el formato serial `[NNN]:->XX%,<-YY%` y los comandos para
compilar, subir y monitorear el puerto.
