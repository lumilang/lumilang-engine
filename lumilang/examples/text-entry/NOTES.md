# text-entry

Three fields a wall panel types into with its own keyboard: a network name, a password and a door code.

## What this demonstrates

- **A field is one node.** `input` draws its own line of text; a tap opens the panel's keyboard over the
  screen, in the language the panel is set to, sized to its glass: ten keys across where they fit, a
  multi-tap pad where they do not, a number pad for a pin.
- **A value the server knows.** The network name is `value: {"$": "ssid"}`: it shows the server's name
  until someone types, and the server's next value shows again after enter.
- **A password never comes from the server.** It has no `value`, draws a bullet a character and leaves
  the panel only once, when enter sends it.
- **A pin is text.** The door code types from the number pad and reports `"0420"`, leading zero kept.
- **Enter waits for enough.** `min_length` keeps the password at 8 and the code at 4; the keyboard's count
  turns red instead of sending.

## What it costs

Measured on an esp32s3: 1,872 B live / 2,492 B at its peak of this document's own memory (the fields' text, outside
LVGL's pool), plus 7,772 B used / 8,552 B at its high-water mark of LVGL's shared pool. The open keyboard adds 532 B
of pool (two widgets that draw every key themselves) and 964 B of the lumilang heap (its key plan and
state), all of it gone when it closes; closed, it holds 72 B of static RAM.

## Look at

At 480x480: the heading, the network name `Workshop`, the two empty fields with their hints and the status
line. Tap the name: the keyboard rises with `Workshop` and its count in its top line.
