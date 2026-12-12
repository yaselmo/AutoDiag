# Offline DTC data

AutoDiag compiles its DTC catalog into the core library. The original explanatory records in the `guides` table in `src/dtc.cpp` are dedicated to the public domain under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The linked references establish code meanings and context. AutoDiag ships its own wording and ships no OEM manuals, SAE tables or scraped code data.

- Generic identifiers and diagnostic-service context follow SAE J2012/J1979 conventions. The descriptive catalog includes common emissions, powertrain and network conditions. The expanded editorial notes cover a smaller set. [Public J1979 reference](https://law.resource.org/pub/us/cfr/ibr/005/sae.j1979.2002.pdf)
- GM P1133 is scoped to an explicitly selected GM profile, since manufacturer-defined identifiers can have different meanings. The entry describes a documented GM strategy and requires verification against the specific engine and calibration. [GM OBD monitor documentation](https://gsitlc.ext.gm.com/gmspo/mode6/pdf/2011/11OBDGG1%20Engine%20Diagnostics.pdf#page=66)
- Inspection sequences and relative priorities are original editorial guidance. A code or matching fuel trim can support an inspection, but neither identifies a failed component by itself. The 10% trim rule is a triage heuristic and not an OEM threshold.
