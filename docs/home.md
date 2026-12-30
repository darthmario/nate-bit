# Nate-bit notes

Start here. These notes cover the whole Nate-bit project: a homebrew home computer with BASIC built in, made for
games and music. They are plain Markdown, so they read the same on GitHub and in [Obsidian](https://obsidian.md).

> [!NOTE]
> The computer isn't built yet. BASIC runs in an emulator today. The chip firmware builds, but it hasn't run on real
> hardware, and no board, case or keycap has been made. [Roadmap](roadmap.md) has the details.

## Pick a path

| I want to... | Read |
| --- | --- |
| Make a game | [Making games](making-games.md), then [BASIC reference](basic-reference.md) |
| Run the emulator | [Desktop prototype and emulator](basic-prototype.md) |
| Wire up a Pico 2 | [First power-on](first-power-on.md), [Pins](pins.md) and [BASIC on a Pico 2](pico2.md) |
| Build or print something | [Hardware](../hardware/README.md) |
| Change the code | [Working on the code](working-on-the-code.md) and [How it works](how-it-works.md) |
| See what's done and what's next | [Roadmap](roadmap.md) |
| Know why it's like this | [Decisions](decisions.md) |
| Look up a word | [Glossary](glossary.md) |

## All the notes

**The machine**

- [How it works](how-it-works.md): the two chips and what happens when you type `RUN`
- [Pins](pins.md): every wire on both chips, and which pins are free
- [BASIC on a Pico 2](pico2.md): wiring, flashing, the SD card, the keyboard and the video chip
- [First power-on](first-power-on.md): the order to test things in
- [Wi-Fi](wifi.md): ideas for later, and what the main board needs for them
- [Custom controller](controller.md): a someday idea, with notes and open questions for an Intellivision-style controller with a touchscreen
- [Controller USB messages](controller-messages.md): part of the same idea, a draft of how that controller and a computer would talk

**BASIC**

- [Making games](making-games.md): build a small game step by step
- [BASIC reference](basic-reference.md): every keyword on one page
- [Desktop prototype and emulator](basic-prototype.md): running it, how it's built and the choices made
- [Compatibility tests](../tests/compat/README.md): rules for adding old type-in programs

**Things to build**

- [Case](../hardware/case/README.md)
- [Keyboard](../hardware/keyboard/README.md)
- [Keycaps](../hardware/keycaps/README.md)
- [Parts storage](../hardware/parts-storage/README.md)

> [!CAUTION]
> Loose keycaps and small parts are a choking hazard for young children, and none of the hardware has been tested.
> Read the warnings in the [case](../hardware/case/README.md) and [keycap](../hardware/keycaps/README.md) notes before a
> child uses it.

**The project**

- [Roadmap](roadmap.md)
- [Decisions](decisions.md)
- [Design summary](design.md)
- [Working on the code](working-on-the-code.md)
- [Glossary](glossary.md)

## Using these notes in Obsidian

1. Clone the repository: `git clone https://github.com/darthmario/nate-bit.git`
2. In Obsidian, choose **Open folder as vault** and pick the `nate-bit` folder itself, not `docs`. The notes link to
   files in `hardware` and `tests`, which only work from the top folder.
3. Open `docs/home.md`.

The repository includes a small settings file, `.obsidian/app.json`. It makes new links ordinary Markdown links, so they
also work on GitHub, and puts new notes in `docs`. Your own window layout, themes and plugins stay on your computer.

When you add a note, link it from this page. Use normal links like `[Pins](pins.md)` rather than `[[Pins]]`, because
GitHub doesn't turn double brackets into links in a repository's files.
