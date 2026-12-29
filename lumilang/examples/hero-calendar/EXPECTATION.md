# hero-calendar: what a person sees

Landscape, 800x480 (TRMNL OG 7.5", 124.5 dpi) and 400x300 (4.2", 119 dpi), `hearth-light` in the `mono` class: black
ink on white paper, nothing grey, no animation, German. Nothing on it is tappable. A board with keys draws its system
bar under the screen, so the screen is 800x440 and 400x262; everything lies above it, 4 px clear of its edges.

- **One card holds the answer, at the left** (about two thirds of the width on 800x480): the next day that has events
  in the calendar, which picture, how far off, which day. Everything else is smaller and sits right of it.
- **The picture** is chosen by the event's title: the first keyword of the table given with the screen that the title
  contains, in any case. The table knows four drawings and each is black: a solid wheelie bin with a leaf cut out of
  it, a tied bundle of newspaper (white, with sheet edges and straps), a flat cardboard box seen from the corner (white
  top with a black tape, a black end, a ribbed side) and a black tied sack. A title that holds no keyword gets a calendar
  leaf, an outline with a black band, two rings and a black dot. The screen knows no other kind of event.
- **How far off**, beside the picture on 800x480: "in", the number of days in tall figures (20 mm, drawn strokes), "Tagen";
  under them the weekday in full ("Mittwoch"), the date large ("21.10."), the title ("Grünabfälle"). A small line
  "Nächster Termin" above (800x480 only). On 400x300 the same words in the panel's own faces: "in 2 Tagen" across the
  top, the weekday short ("Mo"), the title under the picture.
- **Tomorrow and today turn the card inside out**: the whole card is black, picture, words and figures white, and the
  top of it carries the word MORGEN or HEUTE in huge drawn capitals instead of the figures. Two days or more: white card.
  An event that began earlier and runs on is today's, and tomorrow's if it runs that far.
- **Two events on one day** draw two pictures side by side and name both, "A / B"; the weekday and date are the day's.
  Over three, the card names three and counts the rest ("A / B / C / 2 weitere"), still with two pictures.
- **Nothing in the next 14 days**: the card is white, the word RUHE at the top, the calendar leaf with a tick and
  "Keine Termine in den nächsten 14 Tagen".
- **A calendar that cannot be read** (its entity is gone or the read fails): the card is white with no word at the top,
  the calendar leaf with a dot and "Kalender nicht erreichbar"; no day is marked, the list is empty, the weather card is
  as ever. Nothing is made up in its place.
- **The next 14 days** run along the card's foot on 800x480: today with a black triangle over it, then each day's
  initial over its number. A day with events is marked after the picture of its first event: a black square for the bin
  and the leaf, an outlined square for the bundle and the box, a black disc for the sack; the other days are bare
  numbers. (Absent on 400x300.)
- **At the right, top**: the calendar's own name and today ("Haushalt", "Mo 19.10."; absent on 400x300), then a weather
  card: a small drawn picture of the weather (sun, sun behind cloud, cloud, rain, heavy rain, snow, fog, thunder, clear
  night), the temperature in large figures with its degree sign ("11°"), the condition in words ("Regen") and a small
  line "99 %  16 km/h" (humidity, wind; a part the weather has not is left out). Weather unknown: a cloud outline with
  a question mark, "--", "Unbekannt", "Wetter fehlt"; the rest of the screen does not move.
- **Under it, "Danach" and up to four rows** separated by hairlines: the next four days with events after the card's
  day, each with the small picture of its first event, the titles, the weekday and date ("Mi 28.10.") and, on 800x480,
  "in 9 Tagen" at the row's right. Calendars hold events up to 60 days ahead: a row can be that far. With nothing after
  the card's day the one row reads "Nichts weiter in 60 Tagen". A title that does not fit two lines of its row is cut
  with an ellipsis; the card shows it whole. (On 400x300 there is no "Danach" label and no "in N Tagen".)
- A title with a hyphen or space wraps at it (two lines on 800x480 in the card, three under the picture on 400x300). A
  single word longer than the line breaks inside the word.
- The screen changes only when the day, the calendar, the weather or the table changes: once a day and when one of the
  others does.

A wrong build: grey edges or speckle; a figure or a word cut at the card's edge; the card white when the event is
today or tomorrow, or black when it is two days off; one shape for two keywords; a date that is not in the calendar; a
day marked on the strip that has no event; the strip's marks not matching the list; "in 1 Tagen".

Fed by `state_for(today, events, weather, icons, calendar_name)` in `generate.py`: the events of a calendar (a title, a
start day, the days it covers), a weather reading and the keyword table, which is data given with the screen (the
example's own is `ICONS`). Nothing else decides what is shown: no weekday rule, no schedule, no place. The integration
that feeds a panel computes the same 26 keys at each slot and when the calendar or the weather changes.
