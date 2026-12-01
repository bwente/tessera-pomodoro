# Pomodoro

> Needs Tessera 0.4.111 (screen firmware 0.70.0) or newer. Update a screen's firmware before adding the plugin.

A focus timer that runs on the screen itself: work for 25 minutes, take a 5-minute break, and after four rounds a
15-minute one. It looks like the rest of Tessera, in light and dark mode, on every screen from the 2.8-inch CYD to
the 10-inch Guition.

## Set up

1. Add the plugin to a screen in Tessera. The screen builds once. On a screen with a speaker, keep the **Chime** part on
   for a chime when time is up.
2. In Layout, place the **Pomodoro** tile from the library's Plugins group. A tile of two columns or more also shows
   keys.
3. Change the lengths, the number of rounds, Auto start and the popup in the plugin's details on the screen's Plugins
   tab, or on the screen: Settings, Plugins, Pomodoro.

## Using it

- **Tap the tile** to start, tap again to pause.
- **Tap the top row** (Focus and the dots) to open the timer card, with Start, Skip and Reset. It works on every tile
  size, the smallest too.
- **Keys** on a wider tile: start or pause, skip to the next phase, and start over.
- **Time is up:** a popup says so, with a key to start what comes next. With **Auto start** on, the next phase starts
  by itself.
- **The card** (a tap on the top row, or Settings, Plugins, Pomodoro, Open the timer) shows the timer large, with the same keys.
- **The colour:** while the time runs, the card is red for focus and green for a break.
- **The dots** at the top right are the rounds of the set; a done focus turns red.

## In Home Assistant

The screen's device gets two entities for automations, such as a light that turns red while you focus:

- **Pomodoro phase**: `idle`, `focus`, `short_break` or `long_break`.
- **Pomodoro running**: on while the time counts down.

## Good to know

- The timer lives on the screen. It keeps running while you change pages, but starts over when the screen restarts.
- Each screen has a timer of its own.
- It uses nothing outside the screen: no internet service.
- Tried on a Guition 4-inch (ESP32-S3-4848S040) screen, and on the preview bench for the 2.8-inch CYD, the 4.3-inch
  Waveshare and the 10.1-inch Guition. The chime part needs a screen with a speaker; it was not tried on one yet.
