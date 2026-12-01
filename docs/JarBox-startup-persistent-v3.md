# Startup persistent V3 research candidate

Base 02823795161e82c2b41f768bd4e8f827644b7847. PC Lab #1484: three real MiniJVM cold/hot/reset triplets PASS. Median create-to-MIDletRunner-return 122.386/96.844/107.592 ms; ZIP hits 0/380/0 of 674 probes; prepared hits 119/309/119 of 309 candidates. Synthetic fixture, sequential VMs, no device first-surface claims.

V3 experiment exports only already validated raw immutable archive bytes from the native cache, with an atomic temporary-file publication. Fresh process restores only if original local file identity, exact entry name, length, CRC, schema and bounds match. No pointer or transformed instruction persistence. CRC is not authentication; the local stat identity is not a portable cryptographic content identity. Feature is deliberately desktop-fixture only. Tests check invalid pack fallback, case-sensitive identity, private copies, reading an uncached entry after archive transfer and explicit per-archive RAM invalidation.

Before production: measure actual benefit including restore cost; implement SHA256 identity, private per-JAR directory and quota, full group-reset/deletion integration, race-safe publication, and iOS compatibility gates. Do not change game execution/CPU policy. No IPA or main merge.
