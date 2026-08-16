## Flashing the STM32

Run the following commands after installing `west` or sourcing the nix flake:

```bash
west init
west config manifest.path manifest
west update
west build urc_stm32_firmware --board=urc_stm32
```

Flash over SWD with an ST-LINK using OpenOCD:

```bash
west flash
```

No extra flags are needed: the `urc_stm32` board definition
(`urc_stm32_firmware/boards/urc_stm32/`) carries its own OpenOCD config and runner
settings that work around two quirks of this hardware — it connects with SRST
asserted and uses a plain `halt` for the reset-halt step (the default
`reset init` releases the core before OpenOCD can halt it on this board), and
it runs SWD at 400 kHz because the link is unreliable at the default
~1800 kHz during flash erase.

The log line `Unable to match requested speed 2000 kHz, using 1800 kHz` is
informational, not an error: the ST-LINK V2 clock divider cannot produce
exactly 2000 kHz, so OpenOCD uses the nearest supported rate.
