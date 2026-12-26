# Which head unit can run this menu?

**CIC HIGH only.** A model name, a USB socket or a working iDrive knob
does not identify the software platform. Do not try the CIC stick on NBT
or NBT Evo. A new row in the CIC coding catalogue cannot port the menu.

| Head unit | Identification example | What is missing for a port |
|---|---|---|
| NBT (HU-H) | BMW lists the US F10 sedan with NBT from July 2013 through November 2016. | A supported application entry point, target SDK and a display/input adapter. USB map support is not an application loader. |
| NBT Evo (HU-H2) | The BMW overview distinguishes ID4++, ID5 and ID6. Some ID6 configurations have touch displays. | Establish the exact target and its permitted deployment mechanism separately. Test rotary-only navigation first; do not assume touch, or reuse an NBT binary. |

These are identification clues, not a way to detect a retrofit or approve a write.

## What contributors can test today

The CIC build in `tools/build.sh` targets little-endian SH4 and links the menu
to the CIC graphics and layer-manager libraries. QNX also documents a different
graphics model, Screen, which composites window buffers. That documentation
does **not** establish that a specific BMW unit exposes Screen to applications.

Use the [host navigation model](../tests/test_dxmenu_nav.py) for portable
interaction work. Reproduce rotate, push, cancel and timeout with synthetic
events. Check that the first press opens a confirmation with **NO** selected,
that cancelling clears it and that queued presses cannot select another action.
Keep the target read-only and use mock status data. A successful host run is not
a head-unit test.

Before calling a new platform supported, show a documented deployment route,
a matching build, an on-device display and controller trace, and a clean exit
back to the stock interface. Coding and plugin compatibility are separate
questions; neither follows from rendering the menu.

## Sources

- [BMW, Radio / Navigation / Head Unit Identification](https://bmwtechinfo.bmwgroup.com/sib_attachments/B65%2009%2016%20Head%20unit%20overview_2_2019.pdf) — US equipment guide, NBT and NBT EVO sections.
- [QNX 6.6, Overview of Screen](https://www.qnx.com/developers/docs/6.6.0.update/com.qnx.doc.screen/topic/manual/cscreen_compmanager.html) — graphics model, not BMW deployment documentation.
