# camera_age

A camera that goes away when its picture is old, and comes back with the next one.

## What this demonstrates

- **An image that hides by its own age.** `"age": "cam_age"` names the key the panel writes the seconds since the
  last answer to, and `"hidden": "{cam_age > 30}"` reads it. The image keeps loading while it is hidden, so the
  camera's next picture brings it back.
- **Saying so.** The label is shown while the picture is hidden, with the same key in its text.
- **Dead from the start is -1**, which is not above 30: the image then shows its placeholder with `alt`.
- **What a wide screen cuts.** `"fit": "cover"` crops the picture, and `"object-position": "50% 20%"` takes most of the
  cut from the foot, so a face at the door stays in view.
- **Pausing.** While `away` is 1 the panel asks for no picture and keeps the last one
  as long as `cam` holds the same link; a new link shows the placeholder until `away` ends.

## Look at

The host renderer fetches nothing, so the picture is the placeholder saying "Front door", as on a panel whose
camera has not answered yet.
