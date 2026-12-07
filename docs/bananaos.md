# Running on BananaOS

Tested on BananaOS 0.6.0, kernel 7.2.7-banana, RG DS Plus, dual 1024×768 DSI panels.

## Ports dev install

```sh
make libs        # copy device SDL2/freetype dev libs once
make device
make deploy      # /data/qqtest + /data/roms/ports/Qmunana.sh
make run-device
```

## Store

The Store package installs to `/storage/.config/rocknixds/qmunana`; `launch.sh` sets the
data path and `LD_LIBRARY_PATH` relative to the package. See [../store/README.md](../store/README.md).

## Panel/backlight notes

- The launcher may leave the bottom backlight at `bl_power=4`; Qmunana writes
  `/run/banana/backlight-bottom` and keeps it asserted while the lid is open.
- Lid close turns the panels off; Qmunana pauses top rendering, keeps audio playing if
  LidGuard is honored, and re-asserts the bottom backlight + redraws on open.
