# Wi-Fi

What we'd like the computer to do with Wi-Fi, and what that asks of the main board. **Nothing here is built yet.** The
Pico 2 W has 2.4 GHz Wi-Fi and Bluetooth on board, but our firmware leaves them off.

The picture and sound come first. See the [roadmap](roadmap.md).

## Ideas, in a sensible order

| Step | Idea | What it needs |
| --- | --- | --- |
| 1 | Join a home network and set the clock | Wi-Fi in the firmware, and a Settings page for the network name and password |
| 2 | Load games over Wi-Fi, so a friend can send one without moving the SD card | A small server at home, or a page the computer serves itself |
| 3 | Work with [Home Assistant](https://www.home-assistant.io) | An MQTT broker, which passes messages between devices |
| 4 | Filtered internet access | A proxy server at home |
| Later | Bluetooth keyboards and controllers | Separate from Wi-Fi, and more work |

### Home Assistant

It could work both ways:

- **The computer controls the house.** A BASIC program turns on a lamp, or shows the temperature.
- **The house controls the computer.** A doorbell plays a tune or blinks the program lights.

The likely way in is MQTT. A device can
[announce itself to Home Assistant](https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery) that way, and the
computer never needs a Home Assistant password. Each home chooses which lights and sensors to share.

### Filtered internet

The computer would talk only to a proxy, a server at home that fetches pages for it. The proxy would:

- allow only the sites on a list
- cut pages down to text and small pictures that suit a 320 x 240 screen
- handle the encryption modern sites need, which saves memory on the computer

A filter inside the computer isn't enough, because anyone can load different firmware. The home router should also block
the computer from going around the proxy.

## Rules to keep

- Everything works without Wi-Fi. It starts turned off.
- BASIC programs can't read the Wi-Fi password, and it isn't saved on the SD card.
- Passwords, addresses and other details of a real home never go in this repository.

## What the main board needs

The main board needs wireless hardware, connected to the **main chip**. There are two ways to do it:

| | Radio Module 2 on our board | A whole Pico 2 W on our board |
| --- | --- | --- |
| What it is | Raspberry Pi's [wireless module](https://www.raspberrypi.com/products/radio-module-2/), which can use the same driver | The board we already test with |
| Building it | Surface-mount soldering | Ordinary pin soldering |
| Extra memory (PSRAM) | Possible | Not possible: the Pico doesn't bring out the memory pins |
| Built-in storage | We choose. The [design](design.md) says 16 MB | 4 MB |

The module looks like the better fit, because the first board should have room for extra memory. This isn't settled.

Either way:

- **Keep GP23, GP24, GP25 and GP29 on the main chip for wireless.** The Pico 2 W uses these, and nothing of ours does.
- Put the antenna at the edge of the board, with no copper or metal around it. Follow the keep-out area in the
  [module's datasheet](https://datasheets.raspberrypi.com/rm2/rm2-datasheet.pdf).
- Keep metal in the case, such as screws, brackets and cables, away from the antenna.
- Leave room in the 3.3 V supply. The module draws about 270 mA while sending.

## Open questions

- How much memory does Wi-Fi take from BASIC programs? Measure it on a Pico 2 W.
- Does it disturb the picture when one chip does everything? The two-chip version should be safer.
- Do the licenses of the wireless driver and the chip's own firmware fit with our GPL-3.0?
- What should the BASIC commands look like?

## See also

[Pins](pins.md) · [Decisions](decisions.md) · [Roadmap](roadmap.md) · [Nate-bit notes](home.md)
