"""Decode an 8-bit RGB PNG into rows of bytes.

Hand-rolled because the lab has no Pillow; the one decoder `displaysim.py` and
`vivid/analyse.py` share. What `harness.py render` and the bench write is 8-bit
RGB, so nothing else is read.
"""
import struct
import zlib


def _png_inflate(data):
    """(width, height, the filtered scanlines) of an 8-bit RGB PNG held in `data`."""
    offset, image_data = 8, b""
    while offset < len(data):
        length = struct.unpack(">I", data[offset:offset + 4])[0]
        kind = data[offset + 4:offset + 8]
        body = data[offset + 8:offset + 8 + length]
        if kind == b"IHDR":
            width, height, depth, colour_type = struct.unpack(">IIBB", body[:10])
            assert depth == 8 and colour_type == 2, "8-bit RGB only"
        elif kind == b"IDAT":
            image_data += body
        elif kind == b"IEND":
            break
        offset += 12 + length
    raw = zlib.decompress(image_data)
    return width, height, raw


def _nearest(left, up, up_left):
    """PNG's Paeth predictor: whichever neighbour lies nearest left + up - up_left."""
    estimate = left + up - up_left
    distance_left, distance_up, distance_corner = abs(estimate - left), abs(estimate - up), abs(estimate - up_left)
    return left if (distance_left <= distance_up and distance_left <= distance_corner) else (up if distance_up <= distance_corner else up_left)


def _unfilter_row(filter_type, line, above, stride):
    """`line` with PNG filter `filter_type` undone, in place, against the row `above`."""
    if filter_type == 1:
        for x in range(3, stride):
            line[x] = (line[x] + line[x - 3]) & 255
    elif filter_type == 2:
        for x in range(stride):
            line[x] = (line[x] + above[x]) & 255
    elif filter_type == 3:
        for x in range(stride):
            left = line[x - 3] if x >= 3 else 0
            line[x] = (line[x] + ((left + above[x]) >> 1)) & 255
    elif filter_type == 4:
        for x in range(stride):
            left = line[x - 3] if x >= 3 else 0
            up_left = above[x - 3] if x >= 3 else 0
            line[x] = (line[x] + _nearest(left, above[x], up_left)) & 255


def decode_png(data):
    """(width, height, rows) of the PNG held in `data`; each row is a bytearray of R, G, B bytes."""
    width, height, raw = _png_inflate(data)
    stride, rows, above, offset = width * 3, [], bytearray(width * 3), 0
    for _ in range(height):
        filter_type = raw[offset]; offset += 1
        line = bytearray(raw[offset:offset + stride]); offset += stride
        _unfilter_row(filter_type, line, above, stride)
        rows.append(bytearray(line)); above = line
    return width, height, rows
