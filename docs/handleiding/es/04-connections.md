# Conectar su barco

La app recibe datos del barco por wifi: de un multiplexor NMEA 0183, una pasarela NMEA 2000 o
un servidor Signal K. El iPhone o iPad debe estar en la red del barco.

Abra **Ajustes › Conexiones**. Cada conexión indica si llegan datos: **Recibiendo**,
**Sin datos** o **Inalcanzable**.

## Buscar fuentes

Toque **Buscar fuentes**. La app escucha y busca en la red:

- datos NMEA por UDP en los puertos 10110, 2000 y 1458;
- datos NMEA por TCP en los puertos 10110, 2000, 1456, 1457 y 39150, en las direcciones de
  su propia red;
- servidores Signal K.

Elija las fuentes que quiera y confirme. Se añaden como conexiones de entrada, que solo
reciben.

## Añadir una conexión usted mismo

Toque **Añadir nueva conexión** y elija **Red**. Después ajuste:

| Ajuste | Elija |
|---|---|
| **Protocolo de Red** | **TCP**, **UDP**, **GPSD** o **Signal K**, según lo que use su pasarela o servidor |
| **Protocolo Datos** | **NMEA 0183**, o **NMEA 2000** para una pasarela NMEA 2000 |
| **Dirección** | la dirección IP de la pasarela o servidor |
| **Puerto Datos** | el puerto de la pasarela o servidor |

Toque **Hecho**. Por defecto el puerto es 10110 para TCP y UDP, 2947 para GPSD y 3000 para
Signal K. El manual de su pasarela indica qué protocolo y qué puerto usa.

- Los multiplexores **NMEA 0183** y las pasarelas wifi suelen enviar por TCP o UDP en el
  puerto 10110.
- **NMEA 2000** llega a la app a través de una pasarela que lo envía por la red, por ejemplo
  como TCP o UDP. Elija **NMEA 2000** como protocolo de datos si la pasarela envía mensajes
  NMEA 2000, o **NMEA 0183** si la pasarela los convierte.
- **Signal K**: elija **Signal K** con la dirección del servidor.

Toque una conexión para cambiarla, deslícela hacia la izquierda para eliminarla y use su
interruptor para desactivarla.

## Enviar

Para enviar datos, por ejemplo a un piloto automático, active **Transmitir en este puerto** en la
conexión. En una conexión nueva está desactivado. Los ajustes de envío, como el formato, están en
la página Conexiones, en **Salida a GPS o piloto**.

## No disponible en iOS

Las conexiones serie, USB y Bluetooth no están disponibles en iOS.

Para los ajustes de conexión en detalle, consulte
[Connections en el manual de OpenCPN](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic)
(en inglés).

Siguiente: [Gestos](05-gestures.md)
