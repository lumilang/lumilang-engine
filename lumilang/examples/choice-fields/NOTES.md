# choice-fields

A climate panel's two choices (UI-109): the mode as a `select`, the fan as a `segmented` row.

## What this demonstrates

- **A select is a field that lists.** `kind: "select"` shows the chosen option's label; a tap opens the
  options on the keyboard's sheet (six here: two columns), the chosen one lit; a pick reports its value
  (`climate.hvac_mode` with `"heat_cool"`) and closes the list.
- **A segmented row picks in place.** `kind: "segmented"` draws its four options side by side in the
  field; a tap on one reports it at once. On a key board, act steps to the next.
- **A multiselect ticks.** `kind: "multiselect"` lists the seven days; a tap ticks or unticks one, OK
  reports the ticked values joined by commas (`"mon,tue,wed,thu,fri"`), and the field shows their labels.
- **Labels are the panel's, values the server's.** `{"value": "heat_cool", "label": "Auto"}` shows `Auto`
  and reports `heat_cool`.

## What it costs

One widget per field, as a text field; the options sit beside it on the lumilang heap (58 B an option, at most
12). The list is the keyboard's two widgets, built only while it is up.

## Look at

At 480x480: the heading, the mode field showing `Heat`, the fan row with `Auto` filled, and the days field listing Mon to Fri.
