# Changelog

Changes to the unofficial iOS port of OpenCPN, per TestFlight build. All builds so far are
OpenCPN 5.14.2. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

Only builds that went to the external testers get a block of their own. The changes of a build that stayed internal are listed under the next external build.

## [Unreleased]

## [Build 26.51.3] - 2026-12-16

### Added
- Chart downloader: the search field above a catalogue's charts stays at the top while you scroll the list.
- Course Predictor has a button on the toolbar that opens its preferences: the curved line on or off, damping, time,
  distance and turn, with sliders that work on the chart at once, apart for your own ship and for AIS targets.
- The app can send crash reports by itself, in builds where this is set up. It asks once; after OK a report goes to the
  developer at the start after an unexpected stop. Your position, routes and charts are not sent. The switch is in
  Settings > About and Repair > Crash Reports.

### Changed
- Watchdog no longer offers Boundary for a new alarm: its areas come from OCPN Draw, which the app does not have yet.
  A Boundary alarm you already have stays and can be deleted.
- New installs keep their charts in a folder "Charts", in every language. An install that already has "Kaarten" keeps
  using it, and a chart folder you chose yourself stays.
- The AIS target list is a small "Ships" card: per ship the name, distance and speed, and on the right the closest
  approach and the time to it, red in alarm. Search, sorting, range limit and tracks are under •••. A tap on a ship, in
  the list or on the chart, opens a box next to the ship with the closest approach, distance, bearing, speed, the MMSI
  to copy and buttons for Centre, Waypoint, Track and Info. A double tap still opens the info window.
- The CPA alarm follows the curved line: an AIS target that reports a rate of turn, or your own ship with a rate of
  turn sensor, is checked along the turn up to Course Predictor's turn limit and straight on after it. A target that
  turns towards you raises the alarm, one that turns away does not, and a jumpy rate of turn no longer makes the alarm
  flash. Without a rate of turn the CPA is the straight one, as before.
- When the autopilot steers a heading (NMEA 2000, SignalK or APB from the autopilot), the curved line of your own ship
  turns only up to that heading and goes straight on from there, and the CPA alarm does the same. In standby, or when
  the autopilot is no longer heard for 3 seconds, the line turns up to the turn limit again.
- The curved line of an AIS target uses the same averaged rate of turn as the CPA alarm, so a target whose rate of
  turn jumps from report to report no longer makes its line jump.
- Where the CPA point of a curved CPA is shown (a target in alarm, or one whose CPA you show), the curved line runs to
  that point: the turn up to the turn limit, then straight on. Your own line runs to the farthest of its CPA points
  of the targets in alarm. Elsewhere the usual limits stay.
- Where the curved line is drawn, the straight course line is left out. With only a compass, or with the curved line
  off, the straight line stays.
- The curved line of Course Predictor no longer goes round in circles. It stops after 3 minutes, 100 m (AIS targets: 1 NM)
  or 90 degrees, whichever comes first, and no longer follows the minutes of OpenCPN's own course line.
- A crash report names only buttons, menus and windows of the app itself. A name you gave something is left out.

### Fixed
- iPhone with the largest text sizes: Tactics' Performance Parameters fit the screen. The Heel table shows each wind
  speed above its three fields, and the Load button and the switches fit their cards.
- iPhone with the largest text sizes, in Dutch: Tactics' Performance Parameters no longer run off the right edge. The
  Laylines fields show their whole value, a long card title fits, and switches with two lines of text no longer
  overlap the next row.
- Spanish, French, German, Swedish and Italian: the polar checks of Weather Routing and the "Loading Catalog" text
  of the chart downloader are translated.
- iPad: a Dashboard or Tactics panel no longer shows a frame with far too large text, after a switch between row and
  column or at the start.
- Buttons in a form, such as Watchdog's "Sync to Boat", stay readable when you switch between day, dusk and night
  with the form open.
- Dashboard and Tactics: switching a panel between row and column shows the new panel within about a second;
  it took over two seconds, as if nothing happened. The quick screen no longer opens a second time after Done.
- Tactics, Performance Parameters: long option texts wrap inside the sheet, so every field stays in view (the
  Dutch leeway option pushed all fields off the sheet). Shorter Dutch text for that option. Option buttons take the
  new colours when iOS switches between light and dark.
- A plugin window that was still open (dragged down) closes and keeps its changes when you open another window from
  the toolbar, as if you tapped Done. Done in Settings no longer does nothing while the Tactics settings are still open.
- The Done button of a window uses the word iOS uses: "Fertig" in German instead of "Beendet", "OK" in French and
  Spanish, "Fine" in Italian and "Klar" in Swedish.
- The Dutch title of the apparent wind instrument in the Dashboard stays "Schijnbare wind" after Done in its preferences;
  with Tactics on it became a longer title that did not fit.
- At night, black parts of route point and mark icons, such as the Tactics mark, and the names beside them are drawn in
  a dim red instead of black, so they stay visible on the dark chart. Coloured parts keep their own dimmed colour; day
  and dusk are unchanged.
- The CPA alarm along a curved line looks as far ahead as OpenCPN's own: without a TCPA limit, a target that comes
  close after more than an hour raises the alarm too. Near 180 degrees of longitude it takes the short way round.
- The button above the number pad that puts the keyboard away no longer closes the window: what you typed stays.
- iPad: a Dashboard or Tactics panel follows the finger from the first moment its corner is pulled.
- On a Mac with a second display the window no longer stays white when it opens there. Moved to another display, the
  chart fills the window at once and is as sharp as that display allows.
- With a SignalK connection to a server name that cannot be found, or is slow to be found, OpenCPN no longer stops a few
  seconds after the start.
- Quitting the app during or just after a chart database update no longer crashes it.
- A Signal K connection by name now connects by itself when the name is found after the app has started, and
  switching on a connection to a name that does not exist no longer stops the app for seconds.
- Centre view on position, and centring an AIS target, mark or route point, now puts a far target in the middle. Above
  about 45 degrees north or south the chart stopped half a screen short.
- Download Charts: a large catalogue (NOAA, over 7000 charts) no longer freezes the app for minutes. The catalogue shows
  its progress in its row; a tap there stops it, and the catalogue on the device stays as it was. While a large list is
  read, a spinning wheel says so. Search and scrolling in the list respond at once.
- Weather Routing: a boat from another device whose polar is not in the app says which polar is missing, on the boat's
  page, at Compute and on the crossover chart. A polar of the same name in the app can be used with one tap, or another
  chosen; the boat keeps it. This also works when it is the boat's only polar.
- Closing Settings no longer zooms the chart in. On a Mac the toolbar no longer sits lower on one display than on
  another, and on an iPad with an external display the window controls get their room on the right display.

## [Build 14.0.1225] - 2026-12-13

### Added
- Polar says under the name which boats sail with the polar that is open. For one that no boat uses, Use for Boat puts
  it in the place of a polar of your boat or beside it.
- A position is entered in boxes for degrees and minutes with the number pad, the same in Center view,
  the properties of a waypoint, Weather Routing (Choose Position > Enter Position) and Watchdog's anchor
  alarm. The first digit replaces a value, full degrees go on to the minutes, and the bar above the pad
  goes to the next box or pastes a position. A value out of range says why. The boxes follow the format
  set in Settings > Units. Center view starts with the middle of the chart.
- iPad: pull the lower right corner of a Dashboard or Tactics panel to make it larger, up to three
  times. Text and dials grow together. The size stays after Done, a turn of the iPad and a restart.
- About OpenCPN names the source of the background map and coastline: OpenStreetMap contributors, ODbL.
- Weather Routing: a boat's polar has the form of the Polar plugin: Diagram or Table, a row of wind
  speeds with one bright in the diagram, and a speed changed by a tap on its cell. Also best
  angles, angles and wind speeds to add or delete, a polar from your own measurements, the
  crossover chart, a new polar or one from a file, and a boat saved under another name.
- One place for polars, shared by the Polar plugin and Weather Routing: a change in either shows in the other. File in
  Polar has Choose Polar, Save, Save As, Export and Clear Table; the title is the name of the polar that is open. A
  polar from Files is copied into the app, with a question when the app has another one with that name. Polar changes
  only the speeds you enter or record, and Save As and Export keep the angles and wind speeds of the polar. A polar that
  came with the app is kept: saving makes your own copy, which your boats then use. A routing computed before says that
  it has the old polar, with Compute Again. Polar asks to save a new polar that is in no file yet.
- Autopilot Route says why it does not follow a route (you are past its end, or there is no
  position), with a button to reverse the route, and tells you when a route is completed. Switched
  on while a route is active, it takes that route over; switched off, it deactivates the route.
- Weather Routing keeps clear of a finer coastline, the one of the background map: a routing ends much
  closer to a harbour (IJmuiden: 1.6 instead of 7.7 NM), one to a place close under the coast no longer
  fails, and islands and dams are in the way. Between the IJsselmeer and the sea there is no way
  through the locks.
- Weather Routing: the graph of a routing is a page too, with three lines of your choice. At night
  the lines and areas stay apart.
- New plugin Course Predictor, on from the start (Settings > Plugins switches it off): a curved course line
  shows where your ship and AIS targets go when they keep turning as they do now. For your own
  ship it uses the rate of turn from NMEA 0183, NMEA 2000 or Signal K; without one it works it out
  from the compass, or else from the GPS course above 2 knots.
- A plugin's page in Settings says when it has no button on the toolbar, and what Course Predictor waits for.
  The switches under On Chart of Tactics say which data are missing while nothing is drawn.
- Weather Routing is an iOS sheet with Routings, Settings and Result. A new routing is one
  form: from, to, departure, boat, Compute. Places are found by name (OpenStreetMap), tapped
  on the chart, or taken from your marks and the boat's position. The chart shows both ends
  and the isochrones while it computes; the result shows arrival, duration, wind and a table
  of the trip, and Create Route makes an OpenCPN route of it.
- Weather Routing: download a GRIB for the area of a routing, compute the same routing for
  several departures, and choose a boat from the list of polars.
- Weather Routing: a harbour that lies on land in the coastline is moved to the nearest open
  water, shown as "..., at sea". The result says whether the wind came from a GRIB or from
  climatology.
- Weather Routing: the departure wheel follows the iOS 12 or 24-hour clock, all routings can be
  shared as a file and opened again, a boat can have more than one polar, and the graph is
  readable at night.
- Weather Routing has all that the plugin offers: cursor and route position (tap the chart),
  report, statistics, weather table, filter and order, batches with other boats, places and wind
  strengths, line widths and colours, and every field of a routing.
- Weather Routing: Compute stands at the top right of a new routing and of its Advanced page. The
  sheet can be swiped away halfway: the form is there when it opens again.
- A long press on a Tactics panel has four switches under On Chart: laylines, current, wind
  barb and polar. They act at once and stay set after a restart.
- The status box can show the time to the destination (hold the box to choose its fields).
- Settings > Chart Display has its own slider for the size of depth soundings, apart
  from the chart text size.
- Download Charts has Download All under the charts of a catalogue: every new or
  out-of-date chart in one go. A tap while it runs stops it.
- Autopilot Route has a button on the toolbar when the plugin is on. It opens the plugin's
  preferences; it does not start anything.
- Charts: with CM93, a part that has no data at the scale shown (such as the Oosterschelde or
  False Bay) is filled from the less detailed chart, when that one has depths there. Diagonal
  lines mark it as less detailed.

### Changed
- The bar above a number pad has the keyboard symbol instead of a second button Done: only the window itself has Done, and
  it closes at once, also with the keyboard up. On an iPad a number field opens the keyboard at the bottom, not a
  small pad over the fields beside it.
- Weather Routing, Boat: only boats, yours first, each with its polars. A tap takes the boat, the i opens it, and New
  Boat makes one from a polar or opens a boat file. The example boats that came with the app are in a group that
  opens with a tap.
- The list to choose a polar from, in Polar and Weather Routing: Open from Files on top, then the polars of your
  boats and your other ones; the more than 700 that came with the app are in a group that opens with a tap, and
  the search field finds them too.
- Polar and Weather Routing ask the speed of a cell in one small window with its angle and wind speed as the title,
  one OK, and Clear Value; before, three buttons Done were in sight at once.
- While Autopilot Route follows a route, the chart draws it in the colour of an active route.
  The route box shows the distance and time to the next waypoint, and the status box the
  distance to the destination and the ETA for that route as well.
- Settings has the grabber of the other sheets on iPhone: drag it lower to see the chart,
  swipe it down to close. It goes to full height while you type.
- Settings, About and the other sheets come up right after the tap, and Settings goes down
  right after Done.
- A toolbar button that is on (Track, Dashboard and other plugins) is a filled light square with
  rounded corners and a dark icon, dimmed at dusk and at night.
- The tabs of the bars you put away stand level: one place at the top and one at the
  bottom, the same on the left and the right, in portrait and landscape. They keep still
  while the chart moves, also when the chart bar comes and goes. The zoom bar also goes
  away with a swipe on the chart scale next to it.
- Polar Diagram > View: the scale setting is called "Boat speed up to", as it sets the boat speed axis.

### Fixed
- iPad: pulling the corner of a Dashboard or Tactics panel follows the finger smoothly, also to the side or down only.
- A polar from Files that the app already has, also under another name, opens the one in the app. Before, an export
  opened again became a second polar, and the changes in that did not reach your boat.
- Polar's own messages and buttons are translated in all languages of the app.
- The list of polars in Polar and Weather Routing opens at once; on an iPad it took two seconds.
- Watchdog saves an alarm at once when you add, change, switch or delete it; before only when the app went to the
  background, so it was lost when the app stopped while in front. The unit of a value stands beside its field, and the
  form of an alarm keeps its layout at the largest text size.
- Polar and Weather Routing: the first digit replaces the boat speed of a cell, before you had to delete the old one
  first. Polar shows Save in place of Done while a change is not saved. At a large text size the speeds in Polar's
  table are no longer cut off.
- The toolbar and its menu show a check mark for Radar while a radar window or the radar on the chart is open; pypilot
  loses its check mark when its window is closed with Done.
- Tactics: Set Tactics Mark a second time moves the mark; it did nothing while there was one.
- Polar opened an old loose copy of your polar from Files while Weather Routing used another one with the same name; now
  it opens the one in the app. The polar page of Weather Routing has Done.
- The table of a polar, in Polar and in Weather Routing: a slow swipe, a long press or a tap on a heading no longer
  selects cells in black; a swipe scrolls.
- The Dashboard stays in the list of plugins when it is switched off, in every language. In all languages but
  English it went away and could not be switched on again.
- Closing the properties of a waypoint no longer rounds its position when you did not change it.
- Settings > Routes and Marks: the icons of new waypoints and marks can be seen in dark mode, at dusk
  and at night.
- Autopilot Route: the button that reverses the route fits at large text sizes.
- My Charts: a chart file (.kap and others) in the list of chart folders showed "No access" and no
  chart. The app now uses the folder it is in. A folder that shows no charts says why: not found,
  no access (choose it again), or no charts OpenCPN can read.
- A long press on the chart no longer asks to allow pasting. The menu has one line Paste when
  there is text on the clipboard, for a waypoint, a route or a track; only that line reads it. Without
  one of those on the clipboard it says so. Pasting no longer warns about the scale for nothing.
- After a question of iOS or a look at another app the open chart menu stayed on the screen and
  a choice in it (AIS Target Query, for example) did nothing. The menu now closes.
- A message shown right after the answer to another one could stay invisible, with the app waiting for it.
- Settings: rows no longer move a little when day, dusk and night change while a page is open, and the
  waypoint icons and a grey line under Connections change colour too.
- The true heading no longer runs away when a compass sending HDG takes over from one sending HDT.
- Tactics: Polar on the chart also draws with a route that is active in OpenCPN. A waypoint bearing
  from the boat (RMB) goes first.
- Settings opened right after the start was sometimes there but could not be seen.
- A change between day, dusk and night with Settings open: the form of a connection, the list in
  Chart Groups and the chart behind Plugins and About and Repair follow, instead of staying in the
  old colours.
- Navico Autopilot, settings in English: the text of the Change buttons fits in the button.
- Radar (radar_pi) on an iPhone: its window was drawn too wide, with Menu and the zoom buttons cut
  off, and the night colours covered only its left half.
- GRIB on a narrow iPhone with the 12-hour clock: the Next button is beside the time again.
- The Navico autopilot's settings: labels are no longer broken in the middle of a word.
- The grabber of a sheet is easier to catch: it also takes a finger just above the edge, and a
  sheet with a title on two lines, such as that of Tactics, can be dragged by its title.
- The tabs of the bars and boxes put away no longer lie on top of each other or behind a bar that
  is shown: the route box could not be brought back when the zoom bar was on the same side.
- A route that Autopilot Route follows shows Deactivate in its menu and in Routes, not Activate.
- Activating a route brings back a route box that was put away.
- A short tap on a toolbar button while a menu was open showed "Customise Toolbar" instead of
  doing what the button does. On an iPad the keyboard no longer comes up when such a menu closes.
- The app could end when a plugin, such as the radar, drew AIS targets in its own window.
- A window opened from one that stays on top came up out of sight under it, such as Snapshots
  and the values in the Navico autopilot's settings. A tap on Close then ended the app. The new
  window is on top now, and the one under it waits until it is closed.
- Navico autopilot's settings on a narrower iPhone: the buttons at the bottom were not there.
- The keyboard no longer comes up together with a menu.
- On a Mac the tooltip of a button could not be read in dark mode, dusk and night (white on
  light yellow); it now follows the colour scheme.
- Chart groups keep their charts after an update of the app, and the first start after an
  update no longer rebuilds the chart database.
- The app no longer stops responding for seconds when Climatology opens, at the first
  weather route calculation, and when several weather routes are nearly done.
- Tactics keeps its polar file after an update of the app.
- The wind barb and polar Tactics draws at the boat were mostly hidden under the boat symbol;
  they now have their desktop size.
- Charts in the app's own folders are no longer prepared again after each update of the app,
  and the files earlier versions left behind (prepared charts, icons) are removed once.
- Send to GPS over a network connection: nobody listening is reported at once instead of after
  10 seconds, the window responds and can be cancelled while it connects, and a route is no
  longer reported as transmitted when there was no connection. A waypoint can be sent too.
- After adding or removing an instrument in the Dashboard most of the chart stayed black until
  the device was turned.
- While ENC charts are prepared, the spinner under the progress window no longer flashes for
  each chart; it shows only when one chart takes longer than 3 seconds.
- Navico Autopilot's toolbar button no longer has a white square behind its icon.
- Settings opens about three times faster from the second time on.
- Done in Settings closes about twice as fast again when nothing that needs a redraw
  was changed.
- Done in Settings closes about four times faster: the app no longer restyles every
  window when the colour scheme stays the same.
- The search field in Download Charts fills the width again after turning the device.
- Route from Here in the chart menu starts the route where you pressed, also low on the
  screen. It could start a good way higher up.
- Switching on o-charts in Settings > Plugins no longer closes the app.
- At dusk and at night the white status bar no longer flashes back when a sheet closes, and the
  controls no longer move with it.
- Route box: Deactivate also removes the temporary route of Navigate To Here, also when the
  Autopilot Route plugin followed it.
- Autopilot Route: the plugin's red line to the target is drawn on the chart again, and the route
  box shows "Autopilot" while the plugin follows the route.
- Charts: with CM93, open ocean far zoomed out shows as deep water again, not green as a drying
  area.
- The zoom bar and the status box stay at the same height when the chart bar goes (a single chart
  in view) and comes back while the chart is moved.
- Route box: with the Autopilot Route plugin on, an active route shows in the route box, in the
  app's own style, with Deactivate in its settings; the plugin's black Active Route panel is gone.
- Ending the app while a message or a sheet is open no longer gives a crash, also on a Mac.
- Opening an MBTiles chart from Files no longer crashes when another MBTiles chart on the
  screen is still loading.
- Charts: with CM93, large grey areas no longer stay in view far zoomed out when the chart
  reaches below 80° south (seen around Australia and the Pacific).
- Charts: with CM93, zooming in no longer leaves trails of earlier coastlines and text on iPhone and iPad
  (seen around Robert Island). Parts without chart data at that scale are grey, as on the desktop.
- Charts: with CM93, zooming in where a red chart outline shows now shows that chart. In some
  areas (for example around Cape Town) only the outlines and the plain world map were drawn.
- Tactics and Dashboard laid out as a row: the panel stays on the screen beside the
  toolbar; instruments that do not fit scroll sideways with a swipe.
- Tactics and Dashboard: after adding or removing an instrument in the quick settings, a
  floating panel takes the height its instruments need instead of squeezing them.
- The zoom bar and the status box sit just above the chart bar again, in line with the
  tabs of hidden bars, instead of a finger's width higher.
- GRIB: the time slider next to the play button shows at full width; only its knob
  showed, as a half white circle.
- Connection editor: a tap on a field low in the editor no longer pushes Cancel and Done
  under the status bar; the form scrolls and the bar stays at the top.
- In another language than English, the Dashboard button on the toolbar shows its own
  icon instead of the puzzle piece.
- Weather Routing list: with larger text the routing line continues on a second line instead
  of being cut off.
- AIS targets are drawn at the same size relative to the own ship as on desktop. They were a
  third of that size on iPhone and half on iPad.
- Settings > Units on a small iPhone: typing the magnetic variation no longer pushes the page with Done under the status bar; the page scrolls instead.
- Weather Routing configuration: with large text on a small iPhone the date no longer runs under the GRIB Time button; the button moves under the date when the row does not fit.
- In lists with a grey second line (such as WatchDog's New Alarm), a description that does not fit continues on a second line instead of being cut off, also with large text.
- Saving a polar no longer leaves an empty file without .pol next to the saved polar.
- At dusk and at night the buttons of an alert are red like its title and text; a single OK button stayed white.
- Climatology: the toolbar button no longer stays pressed after the window is closed.
- Opening a large file, or one that iCloud still has to download, no longer freezes the
  app while it is copied or unpacked.
- An MBTiles base chart stays visible under vector chart cells that are still loading,
  instead of an empty area until they are ready.
- A window opened from the long-press menu can open a second one (a message, a
  question) without the app stopping.
- A choice in the long-press menu that comes after the menu has closed is ignored,
  instead of crashing the app.

## [Build 14.0.1209] - 2026-12-09

### Added
- Files shared with OpenCPN from Files, Mail or AirDrop open in the app, also when it is not
  running: a GPX file is imported and shown, a GRIB file opens in the GRIB panel, a polar
  (.pol, .csv) is saved for Weather Routing, and charts (.kap, .mbtiles, or ENC or CM93
  charts in a .zip) are added to the chart folders and shown.
- A long press on a chart bar key shows the chart's information: name, type, scale and
  edition, with more details when extended chart bar information is on.
- The chart bar keys show the kind of chart (ENC, RNC, CM93, MBT). Settings > Display >
  Chart Bar > Text in Chart Bar chooses None, Type or Type and Scale ("ENC" over "1:22k").
- The toolbar shows Dashboard, GRIB and Weather Routing directly; other plugins are behind
  •••. A long press on the toolbar, or Settings > Plugins > Toolbar, sets their order and
  how many are on the bar.
- Polar opens with the polar file you last loaded or saved.
- A long press on the status box (also as a bar) chooses floating box or bar and which
  fields it shows, in your own order. A long press on the route box does the same for
  XTE, BRG, VMG, RNG and TTG.
- A long press on the Dashboard or Tactics panel opens a short screen: layout (column or
  row), which instruments it shows in your own order, All Settings… and Hide Panel. The
  same screen opens from Settings > Plugins > Preferences.

### Changed
- A panel at the bottom follows the finger smoothly when you drag its grabber and stays
  at the height where you let go; drag it all the way down to close it.
- On an iPad, a panel such as the AIS target list is a card at the left with rounded
  corners, above the SOG/COG box; the chart beside it stays in use.
- With the iPhone's or iPad's own GPS, the GPS status shows its accuracy, for example
  "±5 m", in green, instead of "0 sat"; an external GPS still shows its satellites.
- Polar diagram: a Diagram | Table switch at the top, a row of wind speeds (All, the speeds
  with data, Max) and one Start/Stop recording button with the time recorded, in place of
  the plugin's controls and the table under the diagram.
- Polar diagram: a View button opens a sheet with the data source (NMEA, VDR file,
  manual), boat speed (STW or SOG), the circles and angle step of the diagram and Filter;
  a File button loads or saves a polar and clears the data after asking. The title stays
  whole between them, in the middle where it fits. With large text each choice stays one
  row in a slightly smaller letter.
- Polar diagram: Filter in the View sheet opens a page that sets how a new speed goes into
  a cell of the table: the highest, the average, or the average within a range below the
  highest.
- Polar diagram: a tap on a cell of the table opens a small sheet with its angle and wind
  speed, to enter the boat speed or clear the cell. On an iPhone the keyboard opens at once
  and the sheet stands above it; the Polar window stays in place.
- Polar diagram on an iPad: in landscape the window is wider (about four fifths of the
  screen, the chart showing on both sides), with the diagram and the table side by side;
  View, Filter and a cell open as popovers.
- Polar diagram: the table is dark in the dusk and night looks, also when the look changes
  with the table open.
- Polar diagram on an iPhone in landscape: the switch, the wind speeds and the record button
  share one row, so the diagram is larger. With large text the record button keeps its
  whole text.
- Polar diagram: the legend lists only the wind speeds that have data in the table.
- Polar diagram: the angle labels stand outside the end of their line, so 170° and 180° no
  longer run into each other; where the diagram is small (an iPhone in landscape) only every
  30° and every other speed on the axis is labelled, and the diagram is a little larger.
- Polar diagram: a switch in the View sheet shows the wind speed in m/s in the chips, the
  table and the legend.
- Polar diagram at dusk and night: each wind speed has its own line pattern, shown in the
  legend; a chosen wind speed is bright and thick above the others.

### Fixed
- MBTiles overlays, such as sea marks, show on top of vector charts again.
- On an iPad, Load in the file menu of Polar opens the file picker again.
- A quick tap on the number pad while it closes no longer puts a digit in another field.
- The GRIB panel keeps its layout when you switch between day, dusk and night or turn the
  device: on an iPad its buttons stay in one row and the panel keeps its rounded corners,
  also when opened again; on an iPhone "Data at cursor position" no longer breaks into
  ever narrower lines.
- On an iPad, the GRIB message ("No valid GRIB file") is no longer half hidden under the
  SOG/COG box: it sits above the boxes and the GRIB panel, and is red at dusk and night.
- Closing the short Dashboard or Tactics screen no longer keeps a copy of the screen in
  memory each time.
- Adding or removing an instrument on the short Dashboard or Tactics screen can no longer
  close the app when the panel is rebuilt meanwhile.
- Polar again opens with the file you loaded last, also when you load a file you used
  before after saving under another name.
- After Done in the short screen of a Dashboard or Tactics panel, the panel stays in its
  own place, also after switching day and night colours; it no longer moves to the top
  of the screen over the north-up and GPS buttons, or to the bottom right corner.
- A second long press on a Dashboard or Tactics panel while its short screen is open no
  longer opens a second screen over it.
- A long press on a Tactics panel opens its short screen again, not the Tactics menu.
- With several dashboards, Plugins > Dashboard > Preferences opens the panel you chose, not
  the first one.
- A long dashboard name is shown in full in the list and at the top of its short screen, on
  two or three lines when needed, also with the largest text.
- With the largest text on a small iPhone, a long instrument name in the short screen of a
  Dashboard or Tactics panel takes two lines instead of being cut off.
- The short screen of a Dashboard or Tactics panel shows the same pictures as "Add
  instrument", so a dial and a text instrument with the same name can be told apart.
- Done in the short screen of a Dashboard or Tactics panel no longer turns half the chart
  black for a moment, and the rebuilt panel keeps its rounded corners and its place below
  the toolbar.
- Instruments added to a Tactics panel in its short screen are kept when the app is
  closed right after Done.
- Polar diagram with large text: the speeds on the axis no longer run into each other
  or into the circles, and the legend keeps clear of the axis.
- High contrast chart colours no longer turn the menus and panels red: they keep the day or
  night look.
- CM93 charts show the same detail as on the desktop at the same scale: zoomed out, light
  flares and platforms no longer cover the chart.
- Quitting the app on the Mac while ENC charts are being prepared no longer crashes it; the
  remaining charts are prepared later.
- "Remove Folder" strikes the folder through at once, and Done right after it removes the
  folder.
- A chart folder that was away when the app started shows its charts again once it is back,
  without "Update Charts".
- After "Update Charts", a folder that now holds o-charts charts shows
  "o-charts"; .oesenc and .oeevc charts count as o-charts too.
- Settings look for o-charts in at most 5000 files and folders of a chart folder.
- Routes, Tracks and Marks no longer show a grey "No routes" over a list that has
  routes; an empty list shows it at once.
- On an iPhone in landscape, a Tactics or Dashboard panel with more instruments than fit
  scrolls with a swipe up or down, so the last instrument can be read.
- A Tactics or Dashboard panel stays floating after Preferences or after turning it
  vertical or horizontal: a double tap on its title no longer fixes it above the toolbar.
- Tactics: a panel with a history instrument (Average Wind, Polar Performance, Wind or Baro
  History) shows all its instruments; the history instrument took the whole panel height and
  pushed the instruments below it out of view.
- Tactics: Polar Performance in a narrow panel shows its title (now "Polar"), the percentage,
  STW (fewer decimals), then max, avg. and avg. TWA with short labels, each on its own line; they
  overlapped on a single line. The export button no longer covers the top of the graph.
- On an iPad, a tap on Done of a window while a popover over it is open no longer closes
  the window and leaves the popover behind.
- On an iPad at dusk and night, the arrow of a popover has its thin edge, so it shows over
  a dark window.
- A row of choices that only just fits (large text) no longer cuts off the last letter of
  its last choice.
- Lights on CM93 charts have a clear ring round them again on the iPhone,
  as on the desktop; buoys and soundings are unchanged.
- Closing the app after the radar window was open no longer ends in a crash.
- Chart Downloader: the page no longer gains empty space at the bottom each time it is
  laid out again, for example after turning the device.
- Chart Downloader: a long chart name takes two lines instead of being cut off at the
  end; a name that is still too long is shortened in the middle.
- Chart Downloader: a catalogue older than a day is updated when you open it. A chart that
  fails to download is tried once more after updating the catalogue.
- Chart Downloader: after a download no other charts are selected, and after a failed
  download the rows keep their look.
- Chart Downloader: the list keeps its place after a download and after Update catalogue.
- WatchDog: the alarm list and New alarm are in Dutch with full names, and each alarm
  has a switch at the right that turns it on or off; the setting stays after a restart.
- WatchDog: the list no longer shows an English row for a moment when it opens, and
  a new alarm or Delete all shows in the list at once.
- Climatology: the loading window keeps its height with the largest text; a long file
  name no longer gets cut off.
- GRIB: the panel slides up from the bottom in one movement once it is ready, without
  the Working indicator or a yellow strip on the chart first.
- Full-screen sheets such as Weather Routing, Polar, Climatology, the Dashboard preferences
  and the boat editor come up from the bottom with a grabber; drag to any height, swipe down
  to close.
- WatchDog: an alarm that went off stays readable in the dusk and night looks (bright and
  bold); "Reset All" is "Alle terugstellen" in Dutch.
- The chart bar stays on after a restart; it went away when the app had been closed while
  only one chart was in view. A chart bar you switched off yourself stays off.
- My charts no longer lists the same chart folder twice after the app was reinstalled.
- Switching to the night look with large text: the SOG and COG box turns red together with
  the chart, without a white flash.
- Chart outlines are on, so the charts of a newly added folder show as outlines when zoomed
  out; they used to appear only when zoomed in close. The setting stays yours after this.
- On an iPad, a long press on another chart bar key right after tapping beside the chart
  information opens the new information; it used to be lost while the first one closed.
- Started in the night look, one tap on the moon gives dusk, in the chart and in the panels,
  also after turning the iPad; a second tap gives day. The first tap used to turn the chart to
  day while the panels stayed dark.
- MBTiles charts now show where there is no vector chart, under the vector charts, instead of
  only their outlines.
- Number fields show the iOS number pad; at dusk and night a red number pad, red on black.
  A Done bar above the pad closes it. On an iPad by day the keyboard stays as it was.
- In Spanish, French, German, Swedish and Italian, My Charts ("No access", "Remove Folder",
  "Choose Folder Again"), the AIS list, chart information, the polar diagram and the
  weather routing progress no longer show English words.
- "Starting OpenCPN…" stays whole with the largest text on a small iPhone: it takes two
  lines instead of being cut off at both sides.

## [Build 13.2.3] - 2026-12-06

### Fixed
- A tap on a key in the chart bar works: it shows or hides an MBTiles chart, or makes
  the chart the reference chart.
- "Show chart outlines" in Settings switches the chart outlines on and off.
- Chart folders chosen outside the app stay readable after a restart.
- A chart folder that is already in My Charts is not added a second time.
- A chart folder in iCloud Drive shows as "iCloud Drive", and one in the Mac's Documents
  folder by its own path, not as a folder of OpenCPN.
- After "Remove Folder" or a swipe, the trash symbol no longer covers "Undo".
- Adding a chart folder that holds o-charts charts (.oesu) no longer closes the app while the
  charts are read.
- Reading o-charts charts (.oesu) no longer takes about half a second per chart. They still
  cannot be shown on iOS.
- A folder that waits to be removed stays struck through after adding another folder.

### Changed
- My Charts: tap a folder to see its charts by kind and to remove it. A folder the app
  can no longer read shows "No access"; tap it to choose the folder again.
- My Charts: a folder with only o-charts charts shows "o-charts" instead of "No charts".

## [Build 13.2.2] - 2026-12-06

### Fixed
- Loading a file that is in On My iPhone > OpenCPN (Polar, Tactics) no
  longer deletes that file and loads nothing.
- After loading a polar file from the "..." menu in Polar, the app no longer stops at a later
  tap.

## [Build 13.2] - 2026-12-05

### Added
- Weather Routing: each routing shows its state at the right of its name, with a symbol:
  progress and distance to go while computing, done, failed or waiting.
- Weather Routing: while computing, the window becomes a half-height sheet over the chart
  (on a phone in landscape almost full height, at the left), so the routes can be seen
  growing; drag the grabber to full height or back. A bar at the top shows the progress
  of the whole run, then done, or how many were stopped or failed.
- After an unexpected stop, the next start offers a crash report in a sheet: app and iOS
  version, device model, the cause and stack where known, and the last actions in the app.
  Share it, open it as a GitHub issue, or choose Not now. Nothing is sent without a tap.

### Fixed
- Weather Routing no longer crashes when the GRIB panel is open without a valid GRIB file.
- No more crash while drawing waypoints after the mark icons were reloaded.
- Waypoint icons are dimmed at dusk and night, like the other chart symbols.
- No more crash when a route is finished from the chart menu while the app asks whether to use a nearby waypoint.
- Weather Routing: "Compute all" with nothing left to compute no longer leaves an endless
  busy bar under the list.
- Download Charts: after Done the chart update is quicker, and preparing ENC charts counts
  up ("3 of 20") instead of showing a distance under the title. Charts and catalogues that
  an earlier build downloaded into the app's own data folder move to the folder a new
  catalogue gets (Documents/Kaarten/ENC/NL_INLAND, for example) at the next start.
- iPad: sheets such as Get forecast keep their height at dusk and night; they grew
  taller when the status bar was hidden.
- A window closed during a switch between day, dusk and night (or light and dark) opens
  again fully in the new look; Weather Routing came back half dark, half light.
- Open sheets turn red at once on a switch to dusk or night, without a white flash; the
  GRIB forecast sheet on iPhone stayed in day colours.
- Segment bars and tab pickers in open sheets (such as World in the GRIB forecast sheet)
  follow a switch to dark mode; they stayed light.
- Tactics laylines, wind barb and current on the chart are dimmed at dusk and night, as
  other chart colours; they were the brightest lines on the screen.
- Glass boxes on the chart (scale) at dusk and night stay dark over land; the land showed
  through as olive behind the red figures.
- Dashboard compass at dusk: the rose and its letters are readable; they were almost black.
- At dusk and night the world background chart is dark: black water and dark land, as
  on vector charts. The water was a large blue-grey area and the land kept its day colour.
- CM93: outside the areas the CM93 set covers, the chart shows the world map instead of a
  large grey area (seen in North America and Asia).
- CM93: charts on screen are drawn also when the centre of the view lies outside the CM93 set.

## [Build 13.1.1] - 2026-11-30

### Added
- Settings > Charts and Tides > Download Charts as an iOS list: your catalogues as rows
  (tap to open, swipe for Edit or Delete), "Add New Catalog" below them, and per catalogue
  its charts with a search field. Tap the cloud to download a chart; a ring fills while it
  downloads (tap it to stop) and a check shows when it is up to date.
- Settings > About and Repair and About OpenCPN show the version as TestFlight does, for
  example "5.14.2 (build 11)", with the commit of the port and the OpenCPN version below
  it. Tap it to copy it for a bug report.
- The compass box, the zoom bar, the SOG/COG box and the route box slide away like the
  toolbar: swipe the compass box or zoom bar towards an edge, or drag a box against an
  edge; a tab at the edge brings it back. With "Hide automatically" they hide with the
  toolbar and a tap on the chart brings them back. Each bar keeps its place after a
  restart.
- Settings > Display > Toolbar: "Bars" Dark or Light, for the toolbar and all bars and
  boxes on the chart. Dusk and Night stay dimmed red.
- Route & Mark Manager: "Share" in the ⋯ menu sends the selected route, track or mark, or
  everything the tab lists, as a GPX file through the iOS share sheet (AirDrop, Mail, Save
  to Files).
- Chart menu: a long press on a tide or current station offers "Show Tide Information".
- Climatology plugin, with its data built in (no download): monthly wind, current and
  other climate layers and cyclone tracks. Weather Routing can use it beyond the end of a
  GRIB.
- Chart menu: "Weather Route Position" on a long press on a waypoint or the chart, also
  while the Weather Routing window is closed.
- Settings lists: swipe a row to the left for Delete, and Edit where the list has one (tide
  data sets, chart folders, MMSI properties, Chart Downloader catalogues). In Settings a
  delete waits until Done: the row stays struck through with Undo, and "Revert Changes" at
  the top brings every such row back.
- The interface follows the system's light or dark appearance, live: toolbar, status box,
  map buttons, settings, lists, menus and messages. The chart keeps the Day, Dusk or Night
  scheme you chose; Dusk and Night keep the interface dark with dimmed red accents.
- Chart menu: "Route from here" starts a route at the spot you pressed.
- The status box can show the distance to the destination and the ETA of the active route.
- The route data (XTE, bearing, VMG, distance, time to go) is a floating box like the status
  box: drag it anywhere, it keeps its place.
- Each plugin with a toolbar button has a "Toolbar button" switch in Settings > Plugins.
- Alarm sounds: a list of the built-in sounds that plays each one when you tap it, and
  "Choose from Files" for a sound of your own.
- Chart Files: one "Update Charts" button; ENC charts are prepared right after charts are
  added, removed or updated. "Rebuild chart database" is under "Repair".
- A new installation uses the device's GPS right away: iOS asks for location access at the
  first start, without first adding a connection. A position source on the boat's network
  that you add later goes first.

### Changed
- The bars and boxes on the chart slide away only to the side: the compass box, the zoom
  bar and the route box to the right, the status box to the left or right. A swipe up or
  down no longer puts a bar away. A new installation starts with all of them put away,
  each with a tab at the side.
- Links in sheets (About, properties of marks, routes and tracks) are in the iOS link blue,
  also once visited.
- Text size follows the iOS setting up to the largest size outside Accessibility; the
  larger Accessibility sizes show as that size for now.
- Small plugin windows on an iPhone are a sheet at the bottom as high as their content, with
  Done; swipe it down to close. On iPad only the radar window is a popover beside its toolbar
  button, closed with a tap beside it; more windows follow.
- Radar: the radar window is an iOS list. Each radar shows its name with a Status row; Select
  radar types and Hide Radar are rows of their own.
- A new installation shows times in the local time of the device instead of UTC (Settings >
  Units can still switch to UTC). Notifications and the MOB mark follow this.
- Weather Routing: Compute, Save as track, Save as route and Export GPX are in the "..."
  menu of its title bar, the progress bar over the full width. The configuration shows the
  boat by name with Choose and Edit beside it; the boat editor has its buttons in "...".
- Climatology in iOS form: an app icon like the other plugins, and its window and Config
  as iOS rows with switches on the right; the loading window as an iOS alert.
- A window title stays centred and is shortened with "..." (Weather Routing, VDR).
- The iOS screens are translated into Dutch, Spanish, French, German, Swedish and Italian.
- Settings > Display > Language lists each language once, in its own name.
- Climatology > Config: a segmented control instead of tabs.
- Settings: rows of one line are 44 points high, as in iOS Settings.
- Dashboard and Tactics preferences as iOS lists: your panels as rows (tap to open, swipe
  to delete, "Add" below them) and the other pages as rows of their own. In a panel, tap an
  instrument to edit it, swipe to delete it, or tap "Edit" to drag instruments into a new
  order or remove them with the red minus. Fonts, units and the Tactics performance
  settings are form rows; "Add instrument" adds the instrument you tap.
- The toolbar, the buttons on the chart, the compass, scale and status boxes are iOS 26
  Liquid Glass: the chart shows through them. The Back, Done and ⋯ buttons at the top of
  Settings and the plugin windows are iOS 26 glass buttons.
- Dusk and night are red only: every sheet, panel and dialog, with its icons, switches and
  plugin windows, and the toolbar and the buttons and boxes on the chart. The status bar
  with the clock is hidden at dusk and night.
- The chart runs edge to edge, under the status bar and the home indicator; the toolbar, the
  buttons and the boxes on the chart stay clear of them. Settings and the panels at the
  bottom run to the bottom edge of the screen.
- Polar: the diagram fills the window. Its settings, Save, Load, Clear Data, Record and the
  data table are in the ⋯ menu in the title bar.
- VDR recordings go to OpenCPN › VDR, visible in the Files app. A recording folder you chose
  yourself stays as it is.
- Settings > Own Ship and AIS is one page: the own ship settings, then the AIS settings,
  each group under its own header, and "MMSI Properties" as a row below them.
- Settings > Plugins: each plugin has an iOS icon after its own icon, dimmed at dusk and
  at night.
- Settings > Plugins is a list with On and Available, each in alphabetical order; tap a
  plugin for its page with Preferences, its description and its manual. A plugin that is
  on also has its button on the toolbar (the separate switch is gone).
- Settings > Charts and Tides opens on your chart folders, each with what it holds, and
  Update Charts; below them Download Charts, Tides and Currents, Chart Groups and
  o-charts. A tide data set shows whether it came with the app.
- Settings: on every page below the main list the title is small and centred in the
  bar between the back button and Done, as in iOS 26; the large title stays on the main
  Settings page only.
- Settings > Chart Display is one page with All Charts, Raster Charts, Vector Charts
  and CM93, instead of three pages. Chart text size, chart object size, high-contrast
  chart colours and Inland ECDIS (with its manual) are on it; CM93 > Offset opens the
  cell offset window.
- Settings > Screen is one page with Language, Toolbar, Status Bar, Chart Bar, Chart
  Buttons and Chart Panes, instead of three pages. The toolbar is shown Always or
  Automatically, with the seconds below; the separate auto-hide switch is gone.
- Ship's bells are under Alerts and Sounds, the own ship scale factor under Own Ship.
- Settings > Units: the magnetic variation is one row, the amount with east or west chosen
  in the row itself (for example 2.0° W), without the note about plus and minus below
  the list.
- The toolbar icons are as bright as the zoom bar and the compass box (white on dark bars,
  black on light bars).
- Routes and Marks in Settings has the same drawing as the Route Manager button.
- The switch "Confirm deletion of tracks and routes" is gone: deleting a route or track
  always asks first, with Delete in red.
- Buttons follow the iOS 26 glass style: a translucent capsule with the text in the normal
  text colour, also Done in the header; no filled blue buttons or blue button text.
  Delete and Remove are red. Messages use the same colours.
- The SOG/COG box and the route box have the colour of the toolbar and the other bars.
- The app's own text always uses the system font and text size (Dynamic Type): the font
  and text size settings under Display > General are gone.
- Chart Display > Advanced has one "Text Size" slider for the text on the chart: chart
  names, soundings, waypoint and route names and AIS labels.
- The iOS 26 look: header buttons are round glass buttons (a chevron to go back, Done
  filled in the accent colour), cards and lists have larger rounded corners, and a row
  swiped to the left shows round buttons with a symbol (delete, edit, details).
- Dashboard instrument titles are at least 11 pt.
- Weather Routing windows follow the iOS layout: settings, statistics, report, plot, cursor
  and route position, the configuration editor and the batch window have their rows on
  cards, values on the right, fields and units one below the other, and buttons as text
  actions where they stood beside a field. Lists of boat files show the file name.
- Lists with several columns in plugin windows show each entry as a row with its details
  below it.
- A new installation starts with Chart Downloader switched on, as OpenCPN does on the
  desktop. The other plugins, o-charts too, stay off; an existing installation keeps its
  choice.
- With large text on a narrow screen, a choice whose value does not fit beside its label
  goes on the line below the label (Vector Chart Display).
- MMSI Properties is an iOS list: per MMSI the ship's name, below it the MMSI, track mode
  and the options that are on; an empty list says "No MMSI properties".
- With large text, a label that does not fit beside its value goes above it (Routes and
  Marks: default icons).
- Settings pages with a switch beside a button (o-charts) put the switch on a row of its own
  and the buttons below it.
- Chart Groups: pick the group in a "Group" row, its folders are listed below it, and
  "Add Folder" offers the chart folders by name. The tree of all folders and the tabs are
  gone.
- Alerts and Sounds: each alert has one "Sound" row with the sound's name; it opens the
  list of sounds, which plays a sound when you tap it. The separate Test button is gone.
- Own Ship: short labels with the unit ("COG predictor (min)"), "MMSI" and its field on one
  row, and "Daily tracks" with a "Starts at" row for the time.
- Screen: "Hide Toolbar Automatically" is a switch with an "After (seconds)" row below it.
- Routes and Marks: the default icons are on the same row as their label, and the scale
  field shows the whole number.
- A new installation starts with the toolbar slid away; the tab at the left edge moves once
  so it is seen. After that the app starts the way you left the toolbar.
- Options is now Settings, in the language of the device, arranged as in the iOS Settings
  app: ten subjects with icons (Chart Display, Charts and Tides, Screen, Units, Own Ship and
  AIS, Routes and Marks, Connections, Alerts and Sounds, Plugins, About and Repair) and a
  search field that finds a setting by its name. On an iPad the sheet is in the middle of
  the screen and as high as what it shows. "Rebuild Chart Database" is under About and
  Repair.
- Choice lists open as an iOS menu with a check mark at the current value.
- Units: bearings is one choice (True, Magnetic or Both), date and time is a choice like the
  other units, and the magnetic variation field fits on the card, also with large text.
- Vector Chart Display is an iOS form with groups; the user standard objects only show for
  the Mariner's Standard category.
- "Chart Rotation Averaging Time" is now "Course-up damping", with a short note, and only
  shows while the chart is course-up or head-up.
- Skewed raster charts are always shown north up; the switch is gone.
- Dashboard instrument titles are at least 11 pt.
- Radar: the window shows a short status ("No radar", "Initializing"); network details go to
  the log. The greyed-out OpenGL requirement is gone (OpenGL is always on).
- Messages and questions are iOS alerts with the system font and capsule buttons; a delete
  action is red and Cancel sits where iOS puts it.
- Settings with one good value on a tablet or phone are no longer in Settings and are always
  on: smooth panning and zooming, 10 Hz updates, OpenGL, texture compression where the GPU
  supports it, smoothing, accelerated panning and the touchscreen interface. The screen
  size is automatic. North up / course up, mouse-wheel zoom, Debug in the chart menu and
  Templates are gone.
- The toolbar settings no longer list MOB (always on the toolbar) or the plugins.
- The chart menu only holds actions for the spot you pressed or the object under it; New
  route, radar and overlay switches, chart groups and zoom are on the toolbar.
- Toolbar icons are dimmed at Dusk and red at Night.
- The Chart Downloader saves new catalogues in OpenCPN > Kaarten (Files: On My iPad >
  OpenCPN > Kaarten). Charts in an existing catalogue's folder stay where they are.
- The chart's context menu (long press, right click, two-finger click on a trackpad) is an
  iOS menu: rounded, system font, a symbol on each line, delete actions in red at the bottom,
  no "..." after items. It opens at the finger or the pointer. The same for the menus of a
  route, waypoint, track and AIS target.
- North up / course up is no longer in the context menu; the compass box at the top right
  does this. The "Main Menu" submenu is gone.
- Settings pages look more like the iOS Settings app: labels without a colon, a thin line
  between the rows of a group, a switch on the right of its text, a "..." button as a
  chevron. Sliders fill the row and show their value.
- On iPad, Display > Advanced is no longer laid out in three columns: each setting is a
  row in a group with a heading, and the explanation is under its group.
- Choices one below the other (Upload format, Network or Internal GPS) are a list with a
  check mark instead of round buttons.
- Settings > Plugins is one list instead of a card per plugin.
- Charts > Chart Files: the chart folders are a list; swipe a folder to the left to
  delete it.
- Chart Downloader: the catalogues are a list with the date and folder under each name;
  swipe a catalogue to the left to edit or delete it.
- Panels at the bottom of the screen (GRIB, AIS target list, autopilot, radar) have a
  handle at the top. Drag it to make the panel a third, half or almost all of the screen;
  drag it down to close the panel.
- Shorter window titles: "Mark", "Waypoint", "Routes", "Route", "Track", and "GRIB" with
  the file name under it. The chart display options have their title in the header.
- Mark properties: the gear (save as default) is in the header.
- Route & Mark Manager: each tab is a list over the full height with the name and, under
  it, the details; an empty list says so. The filter is a search field. The actions are in
  the ⋯ menu at the top (delete actions in red at the bottom); swipe a row to the left for
  Properties and Delete. The grid of buttons is gone, and the layers tab fits the screen.
- Track and route properties are laid out as a form: one setting per row with its value
  on the right, the time zone as a list with a check mark, the waypoint table with room for
  several rows. Actions that did not fit (Print, Split, Extend, To route) are in the ⋯ menu.
- Plugin windows with a title "Name - Plugin" show only the name (Weather Routing).
- Text follows the text size set in iOS Settings, also when it is changed while the app
  is open.

### Fixed
- Tactics: the app no longer crashes at start when laylines or current are shown on the chart;
  the laylines and the current arrow are drawn on the chart.
- Settings > Notifications and sounds after a new installation: each alarm shows its sound
  in one row again; the first visit showed a loose file name field.
- About OpenCPN opens as a full sheet again; it was a small box with only its links.
- Dashboard wind instruments at dusk and night: the boat is dimmed, so both needles stand
  out above it; it was a full red area.
- Tactics and Dashboard panels always open as a floating panel; a Tactics panel with Average
  Wind was a sheet at the bottom that kept its day colours in dark mode, dusk and night.
- Wind History and Baro History at dusk and night: the lines and the TWD and TWS texts are
  in the colour of the values; they were nearly invisible.
- Tactics at dusk and night: the lines and values in Performance, Average Wind and Baro
  History are readable red; at dusk they were almost invisible.
- Dashboard at dusk and night: the needles are as bright as the values (true wind a step
  lower), and instrument colours saved in another light follow the current one.
- Tactics: at dusk and night the layline sectors of the bearing and polar compass are a
  dimmed red, visible but less bright than the values.
- iPad: the Weather Routing report opens as a sheet with its pages; it was an alert with
  only its buttons.
- AIS target list: it stays where you swipe it; with moving targets it jumped back to the
  selected target at every update.
- Text pages (Weather Routing report, GRIB download info, About, help) follow a switch
  between light, dark, dusk and night without closing them.
- An empty list in a plugin window or in Settings shows no table header.
- Weather Routing: values of a routing that is not computed show as "---" instead of "N/A" or
  "nan".
- Weather Routing on a new installation starts with an empty list instead of example
  routes from 2017; routes you made yourself stay.
- Watchdog > Edit alarm: after a switch between light and dark the sound button and the
  switches follow the look; the button was a light grey block in dark mode.
- About: after switching between light, dark, dusk and night the links no longer stand in
  black or white boxes or lose their first letters.
- Dark mode: the status box (SOG/COG), the toolbar and the buttons on the chart are dark
  glass again, as in light mode; the figures were white on light blue.
- Night and dusk: the values of Dashboard and Tactics are in the full red, at least as
  bright as the buttons; they were dim grey on black.
- Dusk and night: the links and small grey lines in sheets (About and others) are a
  readable red; in dark mode the version line under OpenCPN in About is readable again.
- Dusk and night: the scale bar at the bottom left of the chart is red; it was black on the
  dark chart.
- Track properties: no black area behind the first card; the name field is readable again.
- Route Manager on a small iPhone: the tab choice shows its title once, not over the tabs.
- Mark, Route and Track properties fit a narrow iPhone: the colour and tide buttons on
  Extended and the switch on Basic are within reach again.
- Sliders on a page that scrolls (Settings > Chart display) can be dragged again; a swipe
  that starts on a slider's track scrolls the page without changing the value.
- Download Charts: a chart that is up to date shows a check mark again instead of the
  download cloud, also right after it was downloaded (for example the GSHHG basemap).
- The app no longer crashes after the Polar window was closed while instrument data comes in
  (for example when opening and closing several plugin windows one after another).
- An autopilot, Dashboard or Tactics panel you tap comes to the front, also above an open
  sheet. The radar picture still opens below the radar controls.
- Long press on the chart: the menu opens after half a second while the finger is still
  down, with a short haptic tap, instead of only on lifting the finger.
- Download Charts with many catalogues or large text: the page scrolls, also with a swipe
  on the list.
- Settings follows a change of the text size while it is open, with the sheet as high as
  its page.
- Radar: after choosing a radar type the radar picture no longer stays on top of the radar
  controls and the radar window.
- Connections: after switching between dark and light the list of connections follows the
  new look instead of staying dark.
- "Done" and other header buttons stay on one line with large text.
- Tide window with large text: Previous and Next side by side and the time zone below them,
  instead of only Previous; the time zone choice shows its whole name.
- Polar: the diagram and its degree labels fit the width of a phone.
- AIS target list: the buttons stay inside the sheet, "Centre and close" instead of a raw
  label, and no black strip below the panel.
- Routes and Marks: the chart scale for marks shows only when its switch is on, instead of
  the number 2147483646.
- A bar or box on the chart put away to the top edge no longer lies over the clock and
  battery of the iOS status bar.
- Dark mode: Dashboard and Tactics are dark instead of white; input fields are a grey area
  without the white frame.
- Settings: the cards have the same margin left and right and follow the width of the
  sheet; on an iPad no black strip beside them. Alerts and Sounds is as high as its cards.
- A menu (long press on the chart, "..." in Route Manager) no longer opens with the keyboard
  over it; a search field that had the keyboard gives it up when the menu opens.
- iPad: the radar's status window opens as a popover at its button; autopilot panels and
  the radar controls stay panels, two at a time.
- iPad popovers: a window that waits for an answer shows Done and Cancel; a swipe beside a
  popover closes it without moving the chart; after turning the iPad the popover points at
  its button again, and in a narrow app window it is a panel with Done.
- iPad in a window: a panel at the bottom keeps its "..." and title in place, without room
  for the window buttons it does not touch.
- Download Charts: with several catalogues the list no longer scrolls sideways. Each catalogue
  shows how many charts you downloaded and its date instead of a folder path, and "Add new
  catalogue" and "Update Catalog" are rows of their own.
- Chart Downloader > New chart source: a tap on a region such as "Europe" opens or closes it,
  not only a tap on its arrow.
- Charts: after an update or reinstall, opening a chart catalogue or downloading a chart no
  longer fails with "Directory ... can't be created"; chart folders and catalogues saved in
  the app's previous storage location are moved to the current one.
- iPad: a window with a wide desktop layout (Navico autopilot settings) no longer runs off
  the right edge of the screen with its Done button.
- List rows, such as those of the radar window, follow a switch between light and dark while
  the window is open.
- GRIB > Request on a phone: each tab is as high as its own content; World no longer ends in
  a long empty stretch under Download.
- An open sheet follows a switch between light and dark: labels such as "Shallow depth" no
  longer stay black on the dark cards or white on the light ones.
- Tides and currents window: "Data source" shows the name of the file, not its full path.
- Radar: the radar no longer starts transmitting by itself when the app starts, and the
  app sends nothing to a radar (wake or keep-alive) before you open the radar or its settings.
- Crash after changing the language in Settings > Screen.
- Crash when opening Settings > Plugins a second time.
- Zoom and chart position are kept when the app is ended without going to the background
  first.
- After a language change, "Done" and "Cancel" in Settings and the chart orientation word
  ("North") follow the new language.
- The Weather Routing table opened on an iPad as an empty strip; it now opens at half the
  screen with its columns.
- GRIB > Download > World on an iPhone: the text and Download no longer overlap.
- Loading windows (charts, Climatology) stayed light at night; they are now dark and red.
- With large text, Done in a window's title bar no longer breaks over two lines.
- Leaving Settings no longer briefly shows OpenCPN's old compass and GPS box on the chart.
- Settings > Units: the magnetic variation takes only a number from 0 to 180.
- Labels no longer show a word cut in two by a space ("Windsnelhei d").
- Settings > Display: "Light" and "Always" are translated as meant (German showed
  "Leuchtfeuer"), and "Route & Mark Manager" keeps its "&".
- Dates follow the region set in iOS: the ETA on the chart and the dates in lists such as
  Download Charts, and also the MOB mark, notifications, routes and the tide window.
- The ETA on the chart shows the time today, the weekday and the time on another day within
  six days, after that the date; with UTC chosen under Units its caption reads "ETA (UTC)".
  Times follow the 24-hour setting of iOS.
- Settings > Own Ship and AIS: "Starts at" lines up with the other rows of Tracks.
- Settings > Units on an iPad: "Date and Time" and "Bearings" as rows like the units above
  them, no boxed choices.
- Settings > Routes and Marks: no line between "Mark default icon" and its choice below it.
- With LMT chosen under Settings > Units, times and the ETA on the chart are in local mean
  time at the last known position ("ETA (LMT)") instead of UTC. The MOB mark and route
  times then still use OpenCPN's own date form.
- Radar: Navico and Raymarine radars are also found on a second network (for example
  Wi-Fi next to a VPN), and the app no longer sends its wake command every second.
- Radar: no empty white window at the top left after a language change.
- Watchdog: the toolbar button no longer stays pressed after closing its window with Done.
- Translations of the iOS screens no longer fall back to OpenCPN's words after a start
  ("altijd", "licht").
- Settings > Connections: no gap between "Find sources" and "Data Monitor".
- At night the titles of Settings are readable (they were almost black).
- Settings > About and Repair: the cards line up with the other pages and the version card
  is as high as its two lines.
- Settings opened after switching between light and dark mode shows every page in the new
  colours; Charts and Tides kept black behind its cards, Download Charts kept light rows
  with white text.
- Download Charts: on iPad the sheet no longer has an empty area under the catalogues, the
  search field and "Update Catalogue" no longer show on the catalogues page, and the last
  row of a list has no line along the card's rounded bottom.
- iPad: Watchdog > Edit alarm shows "Alarm Action" as a card with its heading, not as a
  white rectangle.
- With "Hide automatically", the toolbar and the bars on the chart no longer hide while a
  context menu is open, so they are there when the menu closes.
- Polar: choosing another number of speed circles or wind degrees no longer leaves the
  diagram empty, and the diagram no longer runs off the right edge.
- iPad: Settings > Connections no longer keeps the processor busy while it is open.
- Plugin settings: a block of settings inside a white card no longer shows as a grey patch
  (Autopilot Route: the mode settings).
- pypilot and Raymarine autopilot: the ⋯ button sits on the left of the title bar, so the
  title is no longer cut short; pypilot's ⋯ menu no longer lists a separate "X".
- Raymarine autopilot: larger text (at least 11 pt) and taller -1/-10/+10/+1 buttons.
- Tactics: instrument titles are at least 11 pt and upright, as in the Dashboard.
- VDR playback: the window has the grey of the other sheets instead of a beige band, the
  file name is shown in full, and the time is no longer against the screen edge.
- Watchdog > Edit alarm: the alarm's settings are a card of rows, label on the left and
  value on the right; "Sync to Boat" no longer lies over the Longitude field.
- Settings > Plugins: a tap anywhere on a plugin's row opens it, also right of a short name.
- iPad: long Settings pages no longer keep the processor busy while they are open.
- iPad: tapping a list or tree, such as the catalogue tree of a new chart source, no longer
  brings up the keyboard.
- Settings: a search result opens its page at the setting, and shows the compass box
  switch with its current value.
- Settings > Chart Display > Vector Chart Display: the first setting no longer sticks out
  above its card.
- Alerts and Sounds: the chosen sound on the right is easier to read, and the sound list
  shows a check mark at the sound that is set now.
- Plugin messages (such as Information in the Weather Routing report) appear as iOS alerts.
- Segmented choices with large text no longer cut off their last word.
- Chart menu: "AIS target list" had no symbol.
- Connections: without any connection, "Add new connection" was wider than the "Find
  sources" card below it.
- The route box opened over the SOG/COG box or under the compass box; the boxes on the
  chart now keep clear of each other and of the toolbar, compass box and zoom bar.
- The SOG/COG box, zoom bar and scale covered the chart bar; they now stay above it.
- The CM93 cell offset window is an iOS sheet: the cells over the full width, the two
  offsets as rows on a card.
- Settings: grey notes and the grey "Search" text turned black when Settings was opened
  a second time; hidden settings no longer show up in search results.
- About: the authors and the licence no longer go blank while you scroll them.
- Settings of plugins are kept when iOS closes the app in the background: Watchdog alarms,
  Autopilot Route preferences, Radar settings, Dashboard windows, GRIB layers and Weather
  Routing display settings were lost after a restart.
- GpsGate buddies ($FRPOS) appear as AIS targets again (OpenCPN fix from master, #5487).
- Double-tapping a tide or current station opens its tide window again; the double tap
  looked at the wrong spot of the chart. The same applies to AIS targets and marks.
- The tide graph fits its window; the curve kept the scale of a smaller window and ran off
  the graph.
- Tide window: high and low water times are right on a day with a double high water
  (Den Helder); a high water was listed after the dip instead of at the top.
- GRIB: a file opened from Files outside the app is copied into the app's GRIB folder,
  so it is still there after a restart and downloads go to the same folder. Before, a
  download after opening such a file could end in "No valid GRIB file".
- Tide window on iPhone: station text, tide times and graph all fit; with six tide times the
  graph was squeezed and its date cut off, and the station text was blank.
- iPad: the app used a full processor core while a long Settings page, or the Connections
  page, was open.
- After a new install, and whenever the chart was not following the boat, the app redrew
  the chart ten times a second even without a position, which kept the processor busy.
- Settings: a plugin you switch on (Chart Downloader, o-charts) shows its page under
  Charts and Tides at once, without restarting the app; switched off, the page goes.
- Settings: "Tides && Currents" now reads "Tides & Currents".
- About: "The OpenCPN Authors" showed an empty page with no way back; the authors and the
  licence now open as a sheet of their own, and License no longer falls off the right
  edge on an iPhone.
- Connections: editing a connection showed Cancel alone on the top line and the title
  with Done below it; the card of an Internal GPS connection was cut off at the bottom.
- Connections: on a narrow iPhone or with a long title, editing or adding a connection
  showed Cancel, the title and Done on three lines; they now share one line and the
  title is shortened. The built-in GPS says "Uses the GPS of this device", and
  "Signal K" fits beside TCP, UDP and GPSD.
- Settings and the chart list survive an app that is closed at a bad moment: the app keeps
  a copy of its settings and restores it when the settings file is empty or incomplete, and
  rebuilds a chart list that was only partly written or damaged. Such a chart list could
  make the app crash at start.
- Connections: at the first start the device GPS connection was missing from the list
  until the app was started again.
- Connections: "Always send RMB and RMC" at normal text size had its info button and switch
  on separate lines below the text.
- Connections: "Adjust Nav data priorities" was cut off at the bottom and the page did not
  scroll further. Settings pages now scroll to their last row.
- Connections: "Output to GPS or autopilot" stood inside its card instead of above it, on
  iPad the priorities row was narrower than the cards above it, and the filter switch stood
  right of the other switches.
- Chart menu: "AIS target list" had no symbol.
- Labels beside a field (such as "Cruising speed (kn)") stood above the middle of the row.
- Plugins: the "Toolbar button" switch was not in line with the plugin's own switch, and
  "Preferences" started left of the texts above it.
- About and Repair: the text in both cards is in the middle, and both cards are equally high.
- Chart Display > Advanced: the three zoom sliders start in one line.
- With large text on an iPhone, Settings no longer cut off or misplace text:
  - Routes and Marks: the scale fields are equally wide and line up on the right.
  - Own Ship: the ship icon type is no longer shortened to "stand...". The switch texts line
    up with the other labels, and "This device" is on one line.
  - Connections: the connection row and "Add new connection" fit the card. "Always send RMB
    and RMC" keeps its info button and switch on its row, and the talker ID, filter and
    netmask rows line up.
  - Plugins: a long plugin name stays beside its icon, with the version below it when they
    do not fit on one line.
  - About and Repair: "Rebuild Chart Database" wraps instead of being cut off.
- The switches in the connections list follow the look: dimmed at Dusk and Night instead of
  green. "Add new connection" uses the accent colour.
- Settings, more fixes for large text and the look:
  - Display > Advanced: the notes are grey text under their card instead of cards of their own,
    there is no blank band at the top, and the CM93 slider is as wide as the others.
  - Display > General: cruising speed no longer cut off. The scale factor sliders go under
    their labels on a phone, and fill the row on an iPad and a Mac.
  - Chart Groups: the folders are as high as their rows (no empty grey area), and a tap in them
    no longer brings up the keyboard.
  - Connections: no blank band above the filter row.
  - About and Repair: both buttons equally high.
  - Status Bar and Toolbar: their first heading lines up with the others.
  - Tides: the long page title wraps also at night.
  - o-charts: the "My Chart Sets" list has the colour of its card in every look (it was
    black at dusk and night), and "System Name" no longer touches the edge.
- Large text on the iPhone: plugin pages (o-charts) fit the sheet, and the Chart
  Downloader tabs share the width without scroll arrows.
- Large text on the iPhone: a long page title wraps instead of running off the sheet, and a
  long tide data file name is shortened in the middle.
- Chart Files on the iPhone: "Add Directory" in full (it was shortened to "Add"), no dark
  strip under the last folder.
- Dark mode in Settings: tide data sets are readable, the chart folder list has no black
  bar under each folder, and info symbols are blue (red only at Dusk and Night).
- Plugins with large text: a plugin's version stays on one line beside its name.
- About and Repair has the same card width as the other pages.
- AIS Targets: lines between the display options, the WPL action as a value on the right,
  and the ship name line of the info block without the empty area below it.
- Routes and Marks: the number fields have one width at the right edge, the icon choices
  show the whole name.
- Settings with large text: group headers no longer run into their card, folder names in
  Chart Groups grow with the text, the font buttons in Screen > General are rows of their
  own, and the Chart Downloader page shows its buttons below the list.
- Settings on the iPad: a page's sheet is as high as its content (no empty area under
  Status Bar), the MMSI field in Own Ship has the width of its digits.
- Settings with large text: a switch whose text takes two lines gets the height for both
  (the second line was cut).
- Settings cards with large text: separator lines no longer run through a tall switch or
  label.
- Action rows in Settings ("New Group", "Add Folder") follow a change to Dusk or Night
  right away instead of staying blue.
- Folder lists (Chart Groups) in dark mode: blue folder symbols and readable names; red
  only at Dusk and Night.
- Own Ship with large text: the fields and the "Show direction to Active Waypoint" switch
  are on screen again (choices no longer make the card wider than the sheet).
- Settings: a page opened for the first time no longer comes out slightly wider than the
  sheet (AIS Targets).
- Chart selection, SCAMIN (which objects show at which scale) and the zoom limits use the
  true chart scale on the iPhone and iPad; they used a scale a third of the true one.
  Charts and objects now appear at the same scale as in OpenCPN on a desktop. The first
  start after the update may open the chart at another zoom.
- The app could crash on Done in Settings with a route or marks on the chart, after a
  setting that reloads the mark icons (chart display, symbol size, sometimes no change at
  all on a Mac).
- The chart scale shown next to the zoom buttons was a third of the real scale on an iPhone
  and half on an iPad (1:4500 where the chart was at 1:13500). It is now right to within
  0.1%, rounded to three figures.
- Chart scale and symbol sizes use the real screen width of each iPhone and iPad model
  (iPhone 17 Pro Max 72.9 mm instead of 69 mm), in portrait and landscape.
- Dashboard: no black band under the instruments when it opens at start; it stays clear of
  the toolbar in landscape.
- Radar: no network details in the status; it reads "No radar" until a radar answers.
- "Toolbar button" was missing for a plugin you had just switched on.
- GRIB panels cut off on iPhone and iPad: the request window (Local models, E-mail, XyGrib)
  and the Settings choices now fit the screen.
- Route & Mark Manager > Marks: opened a second time, the names stood at the right edge.
- The "no tide/current harmonic data" message no longer appears at start when the tide
  data is in the app (on a Mac the app's folder changes at every start).
- Separator lines in Options > User Interface and Own Ship stay with their rows when the
  page scrolls.
- The old desktop menu no longer flashes before the chart menu opens.
- Object Query text was invisible at Dusk and Night.
- White corners around the Options list in dark mode.
- After choosing an alarm sound the sound's switch disappeared from its card.
- The chart update progress message showed "...rking......" instead of its text.
- Buoys, beacons, lines and soundings on vector charts were drawn at about a third of their
  intended size on iPhone and iPad screens. They now have the same size in millimetres as
  OpenCPN means them to have.
- The app could crash on Done in Settings after a change to the chart display, once the
  route and mark manager had been opened.
- Adding a chart catalog in the chart downloader with the keyboard's return key closed the
  window without adding the catalog. Return now works as Done in every window with a Done
  button at the top.
- A right click with a mouse, or a two-finger click on a trackpad, did not open the context
  menu (iPad with a mouse or trackpad, and the iPad app on a Mac).
- Some menu items were in English: "Set Tactics Mark", and "Create Mark" and "Delete Mark"
  after Undo.
- The AIS target list could open as a thin strip without rows. It is now a panel at the
  bottom and says "No AIS targets" when there are none.
- Connections: the talker ID row was cut off at the bottom of its group on iPhone.
- Plugins: the second line of a description could be cut off (o-charts).
- The "Working..." indicator could cover a message (chart downloader).
- Opening a window from the toolbar gave no sign that the tap was taken while the window
  was being prepared; it could look as if the tap was lost. The "Working" indicator now
  shows when it takes longer than half a second.
- The GRIB cursor data had the switch on the left of its name; each row now has the
  name, the values and the switch on the right.

## [Build 9] - 2026-11-26

### Fixed
- Scrolling with two fingers on a trackpad or with a mouse wheel (iPad with a trackpad,
  or the iPad app on a Mac) did nothing. Lists and settings pages now follow the fingers
  and the chart pans.
- Pinching on a trackpad now zooms the chart.
- The first tap right after closing a window (for example on the toolbar after Done) was
  often ignored. Only a tap on the spot where the window was closed is held back now.
- Number and position fields (for example latitude and longitude of a mark) got the letter
  keyboard with word suggestions. They now get the numbers keyboard, without suggestions.
- After closing the font picker the keyboard came up without a tap on a field.
- Tapping a field low on a settings page pushed the whole window up, with the header off
  screen and a black area above the keyboard. The page itself now scrolls the field into view.
- During startup the desktop status line showed for a few seconds.
- After an app update the alarm sounds (AIS, DSC, SART, anchor) and the basemap pointed to
  the previous installation.
- On a Mac ("Designed for iPad") an empty grey strip showed above the chart.
- Opening Options > Toolbar a second time could crash the app.
- A square text box "Course Up / GNSS (0 satellites)" could appear on the chart, also in
  the middle of the screen after rotating, and could not be closed.
- The compass icon became very small when the chart was turned.
- After rotating the device the toolbar, zoom buttons and status box stood for a moment
  at their old place; they now move along at once.
- On iPhone the chart scale next to the zoom buttons disappeared after rotating to
  landscape and back. It now shows on every screen.
- On a settings page that shows extra rows after a choice (own ship at real scale) the new
  rows ran over the rows below and the page did not scroll.

### Changed
- The compass and GPS status icons at the top right are at least 44 pt, large enough to tap.
- In Options the back button names the previous page whenever the name fits, also on iPad.
- About OpenCPN no longer shows file paths. "Send" next to the log file opens the share sheet.
- The status bar is in iOS style and follows the day, dusk and night colours. Options >
  User Interface > Status Bar chooses between a bar at the bottom and a floating box on the
  chart, and which values it shows: SOG, COG, heading, position, distance and bearing to the
  next waypoint. SOG and COG by default.
- The chart bar only shows when more than one chart is available at the current position.
- New toolbar in iOS style with OpenCPN's own icons, 44 pt buttons, no collapse button.
  What does not fit goes behind "More". Swipe it to the left to hide it; a tab at the edge
  brings it back. Options > Toolbar switches each button and each plugin button on or off,
  and chooses between always showing the toolbar and hiding it automatically (back with a
  tap on the chart). MOB is always there. Print and Help are off by default.
- The zoom buttons at the bottom right and the compass and GPS box at the top right are in
  the same iOS style: zoom in and out, follow ship and the chart display options, and the
  chart scale next to them. The compass box shows a north arrow with the orientation in a
  word (North, Course, Head; tap to change) and the GPS status with a word: "No fix", "GPS"
  when the satellite data is old, or the number of satellites, in red, grey, yellow or
  green.
- Messages such as "No tide data" look like an iOS alert: rounded, text centred, full-width
  buttons, no frame.
- Progress windows (updating the chart database, preparing charts, downloads) look like an
  iOS alert too: title on top, the file name instead of the full path, a thin progress bar,
  no elapsed and remaining time.
- Options work like the iOS Settings app: a change counts at once, there is no Apply and
  no Cancel, Done closes. Other windows lost their Apply button; Done applies.
- Settings and other sheets have rounded corners and leave a strip of the chart visible.
  On iPad they are a centred sheet, also in landscape, instead of filling the screen.
- The notification bell sits in the compass box at the top right and only shows when
  there are notifications, in the colour of the most serious one. The list of
  notifications is an iOS sheet with Done; each notification shows its time and an OK.
- The status box with SOG and COG is a floating box by default, in the bottom left corner
  and clear of the toolbar. Drag it anywhere; it keeps its place after rotating and
  restarting. The bar at the bottom is still a choice in Options.
- The Navico autopilot panel floats again, next to the toolbar, and can be dragged.
  Panels at the bottom of the screen have rounded corners.
- The toolbar's auto-hide is the same setting as "Hide toolbar after ... seconds" in
  Options > User Interface; on iOS the default is 5 seconds.
- Buttons on the chart and the toolbar tab have names for VoiceOver.

## [Build 8] - 2026-11-25

### Added
- First build that can be tested outside the internal group, through a public TestFlight link
  once Apple has reviewed it.
- Radar through a mayara-server on the boat's network (mayara_pi plugin), in its own window or as
  an overlay on the chart.
- Data sources that use UDP broadcast or multicast now work. iOS requires a special permission for
  this, which the app now has.
- First TestFlight build. OpenCPN 5.14.2 on iPhone and iPad, adapted for touch and small screens:
  vector charts (S-57 ENC and CM93), a world basemap, charts from the chart downloader or the Files
  app, the device's GPS, and NMEA 0183, AIS, NMEA 2000 through a gateway, and Signal K from the
  boat's network.
- Built-in plugins, all off until turned on: dashboard, GRIB weather, WMM, chart downloader,
  weather routing, watchdog, VDR, polar, tactics, radar, Raymarine and Navico autopilot, pypilot
  and autopilot route. The o-charts plugin is included, but encrypted o-charts charts don't work on
  iOS yet.

### Changed
- Screenshots and the diagnostic log are off by default. They are only for the developer's own
  tests.
- In landscape, the toolbar and zoom bar sit against the edge of the screen and keep clear of the
  camera island only on the side where it is.
- The connection editor shows all fields at once; the "Advanced" section is gone. Sentence filters
  have their own page.
- Settings that apply to all connections are grouped, with output to a GPS or autopilot in its own
  group.
- Source priorities: tap Edit to reorder sources; otherwise the list scrolls.
- Option pages with switches, values and long labels are laid out for a narrow screen.
- OpenGL options, the MMSI list, tides and chart folders fit the screen without sideways scrolling.
- The connection list works like the iOS Wi-Fi list: tap to edit, swipe left to delete, a switch to
  turn a connection on or off, and a status line ("No data", "Receiving", "Unreachable").
- The connection editor puts TCP, UDP, GPSD and Signal K in one row, with the usual OpenCPN ports.
- Source priorities show each source on two lines.

### Fixed
- Crash when the app went to the background and the device was rotated.
- After rotating back to portrait, the zoom bar stood away from the edge of the screen.
- The status box with the bell, compass and GPS icons ended up partly off screen after rotating.
- The follow options in the MMSI editor overlapped. They are now listed one below the other.
- Fields in the UDP connection editor could not be reached by scrolling.
- Crash when closing the source priorities.
- On the iPad, the keyboard popped up when opening the source priorities.
