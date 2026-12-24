# rf32 (formerly heater-lib)

## Workflow
- After each change the user asks for, commit it and push it (origin: https://github.com/o0Zz/rf32.git, branch main), without asking first. One commit per request, with a message that describes the change.

## Architecture
- One protocol = one file (`src/rf32/protocols/<name>.h` + `.cpp`) that holds 100% of the protocol: frequency, on-air format (`PacketFormat`: modulation, baud rate, deviation, sync word...), frame layout, timings, checksum, message builders. Nothing specific to a protocol goes in `radio/`, `hub` or `platform/`.
- The only lines outside that file are the registration: the `ProtocolId` entry and its name (`core/message`), and the include in `RF32.h`.
- `bridge/` (host protocols such as RFXtrx) is the only place outside a protocol file that may map protocols to an external format: it translates `Message`, it never touches the radio or the on-air format.
- The code outside protocols stays generic: a protocol describes itself in physical units, the radio driver computes its chip registers from that. No chip register in a protocol, no protocol name in a driver.
