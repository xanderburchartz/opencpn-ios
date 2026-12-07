# What is different from the desktop

The charts, routes, AIS and plugins work as in OpenCPN on a desktop. The
[OpenCPN manual](https://opencpn.org/wiki/dokuwiki/doku.php?id=opencpn:manual_basic) applies.
This page lists what works differently on an iPhone or iPad.

## Settings instead of Options

**Options** is called **Settings** and is laid out like the iOS Settings app, with ten
subjects: Chart Display, Charts and Tides, Screen, Units, Own Ship and AIS, Routes and
Marks, Connections, Alerts and Sounds, Plugins, and About and Repair. The search field at the
top finds a setting by its name.

![Settings on an iPhone](../img/en/02-settings.jpg)

Some desktop settings are gone because they have one right value on a phone or tablet. They
are always on: OpenGL, smooth panning and zooming, the touchscreen interface. North up or
course up is set with the compass box at the top right.

A row you delete in Settings stays struck through with **Undo** until you tap **Done**.
**Revert Changes** at the top of the main Settings page brings back every deleted row.

## Menus

There is no menu bar. Press and hold the chart for the chart menu
([Gestures](05-gestures.md)). It only lists actions for the spot you pressed or the object
under it. New route, chart groups, zoom and the overlays are on the toolbar.

Panels at the bottom of the screen, such as GRIB, the AIS target list and the autopilots, have
a handle at the top. Drag it to make the panel larger or smaller, or down to close it.

## Plugins are built in

iOS does not let an app load plugins while it runs, so the plugins are part of the app. There
is no plugin manager and you cannot add other plugins. See [Plugins](06-plugins.md).

## Files

Charts, GRIB files, tracks, VDR recordings and logs are in the app's own folder. In the Files
app it is **On My iPhone › OpenCPN** or **On My iPad › OpenCPN**.

To send a route, track or mark to another device, open the Route & Mark Manager and use
**Share** at the bottom of the **⋯** menu (scroll down if you do not see it). It makes a GPX file and opens the iOS share sheet (AirDrop,
Mail, Save to Files).

## Look

- The interface follows the light or dark appearance of the device. The chart keeps the
  Day, Dusk or Night colour scheme you choose. At Dusk and Night the whole interface is a dimmed red, including sheets, panels and the buttons on the chart.

![The chart at Dusk](../img/en/07-dusk.jpg)

- Text follows the text size you set in the iOS Settings app. The font settings of the
  desktop are gone.
- The toolbar and the boxes on the chart slide away to the side. Tap the tab at the edge to
  bring them back ([Gestures](05-gestures.md)).

## Chart bar and outlines

**Settings › Screen › Chart Bar** has **Show Chart Bar** and **Extended information**. **Show Chart Outlines** under **Settings › Chart Display** switches the outlines of the charts on and off.

![Settings › Screen › Chart Bar](../img/en/07-chart-bar-settings.jpg)

## Not available

- Serial and USB connections. Data comes over the network or from the GPS of the device
  ([Connect your boat](04-connections.md)).
- Encrypted o-charts charts. The o-charts plugin is included, but the service that decrypts
  these charts is not.

Back to the [contents](README.md)
