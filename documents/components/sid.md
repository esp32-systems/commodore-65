# SID (MOS 6581)

`source/components/sid`

The sound chip; the C65 has two.

Written for this project. xemu's SID is derived from TinySid, under a non-commercial licence (CC BY-NC-SA) that can't be combined with the GPL, so none of it is used.

## Usage

```c
SIDSTATE sid;
SIDInitialise(&sid,SNDGetSampleFrequency());
SIDWrite(&sid,reg,data);                    // reg 0-31
data = SIDRead(&sid,reg);                   // oscillator 3, envelope 3; the paddles read $FF
SIDRender(&sid,buffer,count,step);          // add count samples to buffer, every step'th (2 : one side of stereo)
```

`SIDWrite()` only stores the register (and counts gate changes); `SIDRender()`, from the sound task, does everything else, so only it changes the voices and the two need no locking. A gate that goes off and on again between two renders still starts the note again.

## What it does

- Three voices : triangle, sawtooth, pulse and noise (combined waveforms are ANDed), ring modulation, hard sync and the test bit. The frequencies are for the PAL clock, 985248Hz.
- The envelopes step at the 6581's rates, with the slower steps of the exponential decay and release.
- The filter is a state variable one (low, band and high pass, and resonance) with a cutoff from about 30Hz to 12kHz, roughly the 6581's. Voice 3 can be switched off.
- The volume.

## Differences from a 6581

It is worked out a sample at a time, not a cycle at a time, and is a model of what the chip does rather than of its circuits : no ADSR bug, no volume register "digis", no 6581 combined waveform tables, and the filter is clean.

## Files

| File | |
| --- | --- |
| `include/sid_module.h` | The interface and the state |
| `src/sid.c` | The emulation |
