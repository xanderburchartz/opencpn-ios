# Connect your boat

The app receives data from the boat over Wi-Fi: from a NMEA 0183 multiplexer, a NMEA 2000
gateway or a Signal K server. The iPhone or iPad must be on the boat's network.

Open **Settings › Connections**. Each connection shows whether data arrives: **Receiving**,
**No data** or **Unreachable**.

![Settings › Connections with the Internal GPS connection](../img/en/06-connections.jpg)

## Find sources

Tap **Find sources**. The app listens and looks on the network for:

- NMEA data over UDP on ports 10110, 2000 and 1458;
- NMEA data over TCP on ports 10110, 2000, 1456, 1457 and 39150, on the addresses of your
  own network;
- Signal K servers.

Select the sources you want and confirm. They are added as input connections, which only receive.

## Add a connection yourself

Tap **Add new connection** and choose **Network**. Then set:

| Setting | Choose |
|---|---|
| **Network Protocol** | **TCP**, **UDP**, **GPSD** or **Signal K**, as your gateway or server uses |
| **Data Protocol** | **NMEA 0183**, or **NMEA 2000** for a NMEA 2000 gateway |
| **Address** | the IP address of the gateway or server |
| **DataPort** | the port of the gateway or server |

Tap **Done**. The defaults are port 10110 for TCP and UDP, 2947 for GPSD and 3000 for
Signal K. The manual of your gateway tells which protocol and port it uses.

- **NMEA 0183** multiplexers and Wi-Fi gateways mostly send over TCP or UDP on port 10110.
- **NMEA 2000** reaches the app through a gateway that sends it over the network, for
  example as TCP or UDP. Choose **NMEA 2000** as data protocol if the gateway sends NMEA 2000
  messages, or **NMEA 0183** if the gateway converts them.
- **Signal K**: choose **Signal K** with the address of the server.

Tap a connection to change it, swipe it to the left to delete it, and use its switch to turn
it off.

## Sending

To send data, for example to an autopilot, turn on **Output on this port** in the connection.
It is off for a new connection. The settings for sending, such as the format, are on the
Connections page under **Output to GPS or autopilot**.

## Not on iOS

Serial, USB and Bluetooth connections are not available on iOS.

For the connection settings in detail, see
[Connections in the OpenCPN manual](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic).

Next: [Gestures](05-gestures.md)
