# weather-epaper: what a person sees

Landscape, 400x300 (NM-EPD-420) and 800x480 (TRMNL OG), `hearth-light` in the
`mono` class: black on white, nothing grey, no animation.

- A white screen. At the left one large picture of the weather, drawn in
  thick black outlines, white-filled clouds, solid black sun, moon, bolt.
- Right of it, large, the temperature with its degree sign, the condition in
  words under it (Home Assistant's own word for the state, in the house's
  language; a word in letters the faces lack is the English one), then two small lines: the place (Home Assistant's home
  name, `zone.home`) and humidity and wind. A name too long for the column is
  cut with an ellipsis on its one line; no name, or Home Assistant's default
  "Home", leaves the line blank and nothing moves.
- A thin black rule across the screen, then five equal columns: the day, a
  small picture of that day's weather, the high in larger type, the low in
  smaller. Today is first.
- Sunny: a solid disc with eight bars. Clear night: a crescent and three
  stars. Partly cloudy: the sun behind a cloud. Cloudy: two clouds. Fog: a
  cloud over three bars. Rain: a cloud with three slanted strokes; heavy rain
  has five. Thunderstorm: a cloud with a bolt; with rain, strokes beside it.
  Snow: a cloud with three asterisks. Sleet: strokes and one asterisk. Hail:
  three dots. Windy: three strokes, two curled. Exceptional: a warning
  triangle.
- Where the glass has yellow, the sun, the bolt and the moon's rim are
  yellow with a black ring; nothing else changes.
- The next 24 hours (HA-66), a second chart: "Next 24 hours" at the left of a
  small line, the rain total and the highest chance at its right. Under it the
  temperature as a stepped black line, one level an hour joined by short
  verticals, on one scale for the whole day, the day's highest and lowest
  temperature written at the left end of its track; a thin rule; under it rain
  bars from the baseline, one an hour, as tall as the amount (5 mm an hour is
  full, a heavier hour stretches the scale, any rain is a visible stub), solid
  where rain is likely (50 % or more, or no chance stated), an outline where
  it is only a chance; under them the hour in two digits on every third hour
  (18 21 00 ...), and the left edge is now. Hours the provider lacks are
  blank, not dashes.
- On the wide panel (800x480) the chart stands right of the temperature, the
  five days stay below. On the regular one (400x300) it takes the days' place:
  a tap on that area, or the act key once it is focused, turns between the five
  days and the next 24 hours; the choice (`view`) lives on the panel and is
  sent nowhere.
- Every word on the screen comes from Home Assistant's language, one document
  for all: the condition (HA's translation), the day names and "Today", the
  chart's title and the decimal sign (the integration's own strings: English
  and German so far, English where a language has none), units from HA's unit
  system (the forecast is read in it, the rain total carries its unit).
- The screen changes only when the condition, temperature, place or forecast
  does; the chart changes when an hour begins.

A wrong build: grey edges or speckle; a rain bar that is an outline when it
should be solid, or the reverse; ticks cut to one digit; the chart's two
halves on different scales (a step at the middle); an axis label away from the
end of its track; a long place name wrapping into the temperature; a picture cut by the screen's edge;
text clipped under the picture; the strip's pictures not centred over their
day; a condition code with no picture.

Fed by `weather-epaper.bindings.json` (display-fleet-ha's `weather.home` and
its forecast binding; the place from `zone.home`'s `friendly_name`, "Home"
mapped to blank; the day chart from `"type": "hourly"` forecast parts, each
twice for the two halves of the day): `cond` and the forecast's `codes` are 1..14, never 0,
so a sunny day survives the integration's falsy-glyph fallback; a sky it does
not know is 14, the warning triangle.
