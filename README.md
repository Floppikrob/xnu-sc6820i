# xnu-sc6820i
Experiment: Darwin/XNU on the Samsung GT-S7262 (Spreadtrum SC6820i, Cortex-A5).

- `hwtest/` - bare-metal tests that run in place of the recovery kernel. Stages 2, 3 and 4 were seen working on the phone.
- `patches/` - changes applied on top of darwin-on-arm/xnu, in name order.
- `.github/workflows/build.yml` - manual kernel build; it fetches the upstream source at a pinned commit.

No firmware, partition dumps or Apple binaries belong in this repository.
