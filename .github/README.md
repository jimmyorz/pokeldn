# pokeldn for Waveshare ESP32-S3-Touch-AMOLED-1.75C

This fork adapts [pokeldn](https://github.com/Decryptu/pokeldn) for the
[Waveshare ESP32-S3-Touch-AMOLED-1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C)
with a round AMOLED display and onboard speaker. The same firmware supports
USB power with or without a battery.

## Installation

### Install via pokeldn (recommended)

Add this URL in **Plugins → Sources**.

```text
https://raw.githubusercontent.com/jimmyorz/pokeldn/refs/heads/feature/waveshare-amoled-175c/pokeldn-source.json
```

1. In **Browse**, install and enable **WS175C Firmware** by jimmyorz.
2. Connect the board via USB.
3. In **Board**, choose **Touch** or **Non-touch** for the Waveshare 1.75C and confirm installation.

After updating the plugin, open **Board** to update the firmware separately.

### Manual installation

Download one merged image from [Releases](https://github.com/jimmyorz/pokeldn/releases)
and flash it at `0x0` with esptool.

| Image | Distribution |
|---|---|
| `pokeldn-radio-ws175c.bin` | Swipe to the second page to start. |
| `pokeldn-radio-ws175c-notouch.bin` | A stored gift starts broadcasting after three seconds without a host command. |

For supported games, app setup and usage, see the [original project](https://github.com/Decryptu/pokeldn).

## Credits

- pokeldn by [Decryptu and contributors](https://github.com/Decryptu/pokeldn#credits)
- Waveshare board support by [jimmyorz](https://github.com/jimmyorz)
- [Board examples and schematics](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C) by Waveshare

## License

[GNU AGPLv3](../LICENSE). See the [upstream notices](../README.md#license)
for trademark and third-party rights information.

The code is licensed under AGPLv3. The license covers this repository's code and nothing else.

pokeldn is an unofficial fan project. It is not affiliated with, endorsed by or sponsored by
Nintendo, The Pokemon Company, Game Freak or Creatures. Pokemon, Nintendo Switch and the related
names and characters are trademarks of their owners. Under section 7(e) of the AGPL, no right to
use those trademarks or any other Pokemon intellectual property is granted.

The authors do not endorse using pokeldn for commercial, promotional or branded events, including
Mystery Gift distributions. Anyone who does so is responsible for obtaining the rights it requires.
