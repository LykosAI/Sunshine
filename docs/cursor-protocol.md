# Cursor Protocol

Sunshine can send the host's cursor to a client as separate shape and position messages instead of
drawing it into the video. The client draws the cursor itself, so it stays sharp at any zoom and can
follow the pointer between video frames.

This is a Sunshine protocol extension on the encrypted control stream. moonlight-common-c exposes it
as `STREAM_CONFIGURATION.hostCursor` and the `setCursorShape` and `setCursorPosition` listener
callbacks.

## Negotiation

| Step       | Field                       | Value     | Meaning                                                  |
|------------|-----------------------------|-----------|----------------------------------------------------------|
| `DESCRIBE` | `x-ss-general.featureFlags` | `0x10000` | The capture backend can report the cursor apart from the video. |
| `ANNOUNCE` | `x-ml-general.featureFlags` | `0x10000` | The client draws the cursor from these messages.         |

The client opts in during `ANNOUNCE` because capture backends pick their cursor mode when the stream
is created (PipeWire's `Metadata` cursor mode, for example). When both bits are set and the control
stream is encrypted (`x-nv-general.useReliableUdp` 13), Sunshine leaves the cursor out of the video
and sends the messages below. Otherwise nothing changes, and a client that does not opt in never
receives them.

The cursor backends today are PipeWire capture (`kwin` and `portal`).

## Messages

Both messages are host to client, little-endian, and travel as the payload of an encrypted control
message (after the `type` and `payloadLength` header).

| Type     | Name            | ENet channel | Delivery              |
|----------|-----------------|--------------|-----------------------|
| `0x5509` | Cursor shape    | `0x08`       | Reliable, in order    |
| `0x5700` | Cursor position | `0x07`       | Unreliable, sequenced |

Shapes have their own channel so a large bitmap never holds up a position update.

### `0x5509` Cursor shape

Sent once per shape per client, when the cursor first takes that shape. The header is the layout
Foundation Sunshine uses for its local cursor, with the field it reserved defined as the pixel format.

| Offset | Type  | Field          | Value                                                          |
|--------|-------|----------------|----------------------------------------------------------------|
| 0      | `u8`  | `version`      | 1                                                              |
| 1      | `u8`  | `flags`        | `0x01` carries pixels (always set), `0x02` visible             |
| 2      | `u16` | `header_size`  | 28; skip any extra header bytes                                |
| 4      | `u32` | `shape_id`     | Shape identifier, never reused on a host                       |
| 8      | `u16` | `width`        | Width in pixels                                                |
| 10     | `u16` | `height`       | Height in pixels                                               |
| 12     | `i16` | `hotspot_x`    | Column of the pixel at the pointer position                    |
| 14     | `i16` | `hotspot_y`    | Row of the pixel at the pointer position                       |
| 16     | `u32` | `total_size`   | `width * height * 4`                                           |
| 20     | `u32` | `offset`       | Byte offset of this chunk in the pixel data                    |
| 24     | `u16` | `chunk_size`   | Pixel bytes in this message, at most 60000                     |
| 26     | `u16` | `pixel_format` | 0; ignore shapes with any other value                          |
| 28     |       | pixels         | `chunk_size` bytes                                             |

Pixel format 0 is 4 bytes per pixel in B, G, R, A order with straight (not premultiplied) alpha, rows
top to bottom with no padding. Read as a little-endian `u32`, a pixel is `0xAARRGGBB`.

A shape larger than one message is split into chunks with increasing `offset`, consecutive on the
channel. A chunk at offset 0 starts a shape; the shape is complete when the chunks add up to
`total_size`. The host paces chunks to the client's acknowledgements so they never fill the ENet
reliable window ahead of other control messages, so a position can name a shape whose chunks are
still arriving.

The bitmap is in the host's capture pixels, so it is as large as the cursor would be in the
uncompressed capture. The position message carries the scale to the video.

Clients cache shapes by `shape_id` for the length of the connection. The host keeps ids stable while
it runs; a shape it has evicted from its own cache comes back under a new id.

### `0x5700` Cursor position

Sent when the cursor moves, changes shape or visibility, and once more about 100 ms after the last
change, in case the final update was lost.

| Offset | Type  | Field          | Value                                                       |
|--------|-------|----------------|-------------------------------------------------------------|
| 0      | `u8`  | `version`      | 1                                                           |
| 1      | `u8`  | `flags`        | `0x01` visible                                              |
| 2      | `u16` | `bitmap_scale` | Video pixels per shape pixel, in units of 1/4096            |
| 4      | `u32` | `shape_id`     | Current shape, or 0 before the host has one                 |
| 8      | `u32` | `seq`          | Increases with every message; drop any not newer than the last |
| 12     | `i32` | `x`            | Hotspot column in video pixels                              |
| 16     | `i32` | `y`            | Hotspot row in video pixels                                 |
| 20     | `u16` | `frame_width`  | Encoded frame width                                         |
| 22     | `u16` | `frame_height` | Encoded frame height                                        |

The cursor is not visible when an application hides it or the pointer is on another output than the
one being streamed.

## Coordinates

`x` and `y` are in the encoded video frame, the same pixels the decoder outputs, including any border
Sunshine added to keep the display's aspect ratio. A client that scales or zooms the video applies the
same transform to the cursor:

```
scale = displayed_video_width / frame_width
left  = video_left + (x - hotspot_x * bitmap_scale) * scale
top   = video_top  + (y - hotspot_y * bitmap_scale) * scale
size  = (width * bitmap_scale * scale) x (height * bitmap_scale * scale)
```

<div class="section_buttons">

| Previous    |                                  Next |
|:------------|--------------------------------------:|
| [API](api.md) | [Troubleshooting](troubleshooting.md) |

</div>

<details style="display: none;">
  <summary></summary>
  [TOC]
</details>
