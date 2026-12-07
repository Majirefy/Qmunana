# Qmunana architecture

Qmunana is a C++17 SDL2 app with two KMSDRM windows. BananaOS's menu releases DRM before
starting a Port/Store app; SDL's KMSDRM backend takes both DSI panels.

## Displays

- `display 0` — top DSI-2, `(0,0)`, 1024×768, 60 fps.
- `display 1` — bottom DSI-1, `(1024,0)`, 1024×768, 4 Hz or on change.

The top window uses SDL's OpenGL ES 2 renderer; the bottom uses a second accelerated
renderer. Both are independent KMSDRM windows.

## Main loop

1. Poll libmpv, update position/EOF.
2. Poll Goodix touch, gamepad and the BananaOS OSD/brightness files.
3. Handle lid open/close; pause top rendering while the lid is shut.
4. Draw the top screen (cover, lyrics, header, toast, dissolve overlay).
5. Draw the bottom screen when `cur/playing/mode/tab` changes or every 250 ms.
6. Keep the bottom backlight asserted while the lid is open.

## Data

At runtime the app reads `QMUNANA_DATA` (default `/data/qqtest/data`) for cookies, resume,
avatar, cover/lyric caches. `QQ_STATE_DIR` holds LidGuard recovery notes. The Store launch
script points both at the app's own `data/`.

## Audio

`libmpv` is configured audio-only:

```text
vo=null
ao=alsa
audio-stream-silence=yes
```

`AmpWatch` watches `/dev/kmsg` for the aw88166 "device start failed ... retry = 4" message
and sends `ao-reload`.

## Transition

On a track/source switch the old top frame is rendered into an offscreen target. The new
frame is drawn normally and the old target is alpha-blended over it for 360 ms. The timer
starts on the first new frame, so slow cover/lyric loads do not consume the fade.
