# Audio

Sound and music, how `examples/EACP` drives them, and the MakeASound gap log.
Moved out of `CLAUDE.md`, which keeps only the rules.

Sound and music both play, out of the box, with nothing shipped alongside the WAD.

The output device comes from
[MakeASound](https://github.com/eyalamirmusic/MakeASound) (miniaudio behind
`DeviceManager`, RtMidi behind `MidiManager`), a CPM dependency of `examples/EACP`
alone — audio is the *host's* job, not the engine's. The music is voiced by an
emulated OPL3, [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3), which is
fetched at the **root** instead, because unlike the rest of the audio path it is
testable and the test binary needs it too.

Four files, all GPU-free:

| File | What it is |
|---|---|
| `Audio.{h,cpp}` | the device, the producer, the mix |
| `Genmidi.{h,cpp}` | the IWAD's OPL instrument bank, decoded |
| `OplPlayer.{h,cpp}` | the synth: voice allocation over the emulated chip |

`View` owns an `Audio` and calls `audio.pump()` once a display refresh, **ahead of
the early return** that skips refreshes no tic falls on — the device wants feeding
either way.

Six things to know.

- **The mixer is pulled on the main thread, and this is the design, not a shortcut.**
  `Doom::soundBuffer()` mixes 512 frames *on the call*, reaching into the same engine
  state `Doom::updateGame()` writes. Pulling it from the device's callback — which is
  what `DOOM.h`'s comment about a lock describes, and what the deleted SDL example
  did — means holding a lock across the mix, on the audio thread. Pulling it from the
  thread that steps the engine removes the lock outright. What crosses the thread
  boundary is `MakeASound::SPSCQueue`, wait-free at both ends, carrying frames that
  are already finished.
- **The queue's occupancy is tracked separately, and it has to be.** `SPSCQueue` does
  not report its own size, and the producer needs it to know when to stop pulling.
  `Audio::queued` is an `std::atomic<int>` the producer adds to and the consumer
  subtracts from. The asymmetry is what makes it safe: the consumer only ever
  publishes a count *at or above* the true one, so a stale reading makes the producer
  wait a refresh — it cannot make it overrun. The capacity is then provably enough
  (`audioQueueFrames` = the headroom, plus the one chunk that tops it up, at the
  highest rate a stream is opened at).
- **The producer's clock is the stream, not the wall.** Frames are made one MIDI
  tick at a time — `sampleRate / 140`, with the remainder carried so 140 chunks come
  to exactly one second — and each tick's register writes land at the start of the
  frames they affect. This is what an in-process synth costs you and an out-of-process
  one does not: the producer runs *ahead* of the device by design, so pacing the music
  by the display's refresh would scatter every note by up to a whole tick.
- **512 frames at 11025 Hz is 46ms, and it is the floor under a sound effect's
  latency.** There is no smaller unit to ask the mixer for — one block is longer than
  a tic. It waits in a staging buffer and is drained across chunks, so it does not
  size the queue; music, which has no such granularity, is only ever the queue's 40ms
  behind.
- **The resampler carries its phase and its previous frame across the block
  boundary.** Restarting either per block puts a step at every join, 21 times a
  second.
- **The stream is built by hand rather than from `getDefaultConfig()`**, which also
  opens the default *input* — and asking for a capture device is what puts a
  microphone permission prompt in front of a game that never records anything.

## The music is an OPL, and that is why it needs no assets

`Doom::tickMidi()` hands back MIDI messages, not samples, so something has to voice
them. A General MIDI synth would need a sound bank shipped alongside the game — tens
of megabytes against a 4 MB shareware WAD. An OPL needs nothing, because **DOOM's
music was composed for the Adlib and the patches are already in the IWAD**:

```
GENMIDI  11908 bytes  ==  8 + 175 * (36 + 32)
```

`#OPL_II#`, then 175 instrument records, then 175 32-byte names — 128 General MIDI
melodic instruments and 47 percussion voices keyed by note. `Genmidi.cpp` decodes it
by offset rather than by casting a struct onto the bytes, so neither this machine's
padding nor its endianness can change what comes out.

Four things the bank turns out to say, none of which were assumptions worth making —
`Tests/Port/GenmidiTests.cpp` pins each, and the first two were written wrong first
and corrected by the test:

- Program 127 is `Gun Shot`, with a space.
- **Three of the 47 percussion voices are *not* fixed-pitch.** A player that assumes
  every drum ignores its note is wrong about three of them.
- 32 of the 128 melodic instruments are double-voice, so one note takes two of the
  chip's channels.
- Two *melodic* instruments are fixed-pitch.

`OplPlayer` is the synth over Nuked-OPL3: 18 two-operator voices across the OPL3's
two banks, stolen oldest-first (a voice the sustain pedal is holding goes before one
the score still has down). Notes become an F-number and a block by the chip's own
formula against its 49716 Hz clock rather than by a lookup table, so pitch bend is
just a fractional note. Velocity, channel volume and expression multiply into a gain
and then into attenuation steps at the chip's 0.75 dB each — **and only the carrier
is attenuated unless the patch is additive**, because in FM the modulator shapes the
timbre rather than carrying the level.

**The fallback path is still there and still justified.** A WAD with no GENMIDI, or
no audio device to render into, falls back to sending MIDI out of the process on a
**virtual port named `PureDOOM`** — which appears in the system's MIDI graph and
plays to nothing until the player routes it into a synth. RtMidi has no virtual ports
on Windows, which is also the one platform shipping a General MIDI synth as an
ordinary output port, so there the fallback's fallback is a real port, preferring one
that names itself a synth. That path alone uses `Engine::midiTime()` — the wall clock
in 140ths — because an external synth is not paced by our stream.

## What the tests reach, and what they still do not

`SimTests` compiles `Genmidi.cpp` and `OplPlayer.cpp` directly and links
`nuked-opl3`, exactly as it already does with `EngineAccess.cpp`. **This is the first
time anything in the suite has been able to assert on sound**, and it works for one
reason: the chip is emulated, so rendering is arithmetic rather than a device — the
player produces exactly the frames asked for, when asked, with no audio hardware and
no timing. Fifteen cases: the bank decodes and rejects rubbish, a note sounds, a
release decays to silence, a zero-velocity note-on releases (getting that wrong wedges
every voice on), stealing never exceeds 18, a doubled instrument takes two voices and
gives both back, percussion sounds, hard-panning is silent in the other channel, and
channel volume changes loudness.

They are **property checks, not a golden**. A golden over rendered samples would pin
Nuked-OPL3's exact output, which is upstream code this repository does not own and has
no business measuring.

Still with no gate at all: the mixer, the MUS reader, the device, the resampler and
the mix. Which is exactly how the two defects below survived.

Two engine defects this surfaced, both in `Host/Sound.cpp`, both previously
unreachable and so unfixed:

- **The MUS delay was a mis-parenthesised variable-length quantity** — the mask landed
  on the accumulator instead of the byte, truncating any rest longer than 127 ticks
  (0.9s). Corrected. It was documented at its site as preserved *because* nothing
  called it; the port calls it now.
- **Sound effects played at an eighth of their level.** The sound settings hold 0-15
  (the menu slider's range) and the mixer's volume tables are indexed 0-127.
  `setMusicVolume` already scaled by 8; `startSoundHost` did not. Fixed there rather
  than at the two sites carrying vanilla's own commented-out `/* *8 */`, because
  `soundSettings().sfxVolume` is one field doing two jobs and scaling it in place
  would put 120 into a slider that counts to 15. Measured: peak mix level went from
  ~2,500 to ~20,000 of 32,768 over the same attract demo.

Both were found the only way they could be: by instrumenting a running game and
reading the score out of the WAD. The same run measured the rest — the device opened
at 48 kHz, the queue held between 550 and 1920 frames against its 1920 target and
never emptied, sound effects peaked at 0.82 of full scale and the OPL at 0.28 (which
is where `musicGain` at 0.8 comes from, rather than from taste), MIDI ticked at
138/second against the nominal 140, and the message rate matched the score's own —
8.8/second against `D_E1M5`'s first-30-seconds density of 9.8.

That last figure is worth keeping. It looked like a bug for an afternoon: 8/second
against `D_E1M1`'s average of 60 is a sevenfold discrepancy, and the search went
through the tick clock, the drain loop and the MUS delay decode before the answer
turned out to be that **the attract demo plays E1M5, not E1M1**, and E1M5 opens on a
slow bass line at 9.8 messages a second. Measure the thing that is actually playing.

## MakeASound Gap Log

The same rule as the eacp gap log (`docs/EACP_GAPS.md`): MakeASound is not
modified from here. Found while wiring audio, in the order the port hit them.

1. **No synth.** `MidiManager` carries MIDI faithfully to a port, but a port is not a
   sound. Worked around here rather than blocked on: DOOM's music was written for the
   Adlib, so this port voices it with its own OPL over Nuked-OPL3 and needs no bank
   shipped with it (see above). That is DOOM-specific and belongs where it is; the
   *general* gap is unchanged, and having built one, three things about its shape are
   now measured rather than guessed:

   - **The interface wants to be `render(Buffer&)` plus `send(MIDI::Event)`.** Both
     halves already exist in MakeASound's vocabulary, and `MidiBlockSync` already
     solves the input half — it assigns sample offsets, which is exactly what a
     synth's `send` needs and what `MusicDeviceMIDIEvent`'s last parameter takes.
   - **Rendering into the caller's buffer is what makes it testable**, and that turned
     out to matter more than anything else here: it is the *only* part of this port's
     audio path with a gate over it, because a synth that renders on demand needs no
     device and no timing (`Tests/Port/OplTests.cpp`, 10 cases).
   - **On Apple platforms it is nearly free.** `kAudioUnitSubType_MIDISynth` is a
     public C API with a General MIDI bank already on the machine, renders
     non-interleaved float — `Buffer`'s own layout — and compiles clean under
     `-Wall -Wextra -Wpedantic` with no Objective-C. Windows and Linux have no
     equivalent and need a bundled soft synth (TinySoundFont is MIT, single-header,
     no dependencies, and its `TSF_STEREO_UNWEAVED` mode is also planar).

2. **`getDefaultConfig()` always opens an input device**, so an output-only app gets a
   duplex stream and, on macOS/iOS, a **microphone permission prompt** it has no use
   for. There is no `getDefaultOutputConfig()`, and building the config by hand also
   means reimplementing the rate choice: `pickCompatibleSampleRate` takes two
   `DeviceInfo`s and has no output-only form. Workaround:
   `examples/EACP/Audio.cpp` builds the `StreamConfig` itself and picks the rate with
   a local `chooseSampleRate`.

3. **`SPSCQueue` does not report its occupancy.** `push` returning false is the only
   signal, and by then the producer has already generated the data it cannot place —
   which for a pull-model source like DOOM's mixer means the samples are *gone*, not
   merely delayed. A `size()`/`space()` on the producer side (a relaxed load of the
   two indices, no extra state) would let a producer decide *before* generating.
   Workaround: `Audio::queued`, an `std::atomic<int>` alongside the queue, which is a
   second copy of state the queue already holds.

4. **`openVirtualOutput` throws on Windows rather than reporting unsupported.** The
   platform capability is knowable in advance, so a `supportsVirtualPorts()` — or the
   call returning `bool` — would let a caller choose its fallback without using an
   exception for control flow. Workaround: `Audio::openMidi` catches and falls back to
   a real port.

5. **No typed decoder from raw MIDI bytes to `MIDI::Event`.** `MIDI::toBytes` exists
   for the send path, and `sendMessage(const std::uint8_t*, std::size_t)` takes raw
   bytes, but a caller holding a packed status/data triple — which is exactly what
   `Doom::tickMidi()` returns — has to know that program change and channel pressure
   are two bytes and everything else is three. A `MIDI::fromBytes` (or a
   `messageLength(status)`) would put that table in one place. Minor; the port spells
   it out at `Audio::sendMidi`.

6. **On the web, the default output device reports no channels.** miniaudio's Web
   Audio backend describes its one device with `channels = 0`, meaning *any*, and
   `buildDeviceInfo` takes the largest native channel count as the device's, so
   `getDefaultOutputDevice()` returns a device with `outputChannels == 0` that
   opens and plays stereo perfectly well. A caller checking for an output device,
   as this port did, concludes there is none and runs silent. Reporting 2 (or the
   `AudioContext`'s `destination.maxChannelCount`) when the backend says *any*
   would fix it. Workaround: `canPlay` in `examples/EACP/Audio.cpp` accepts a named
   `Backend::WebAudio` device whatever its channel count.

7. **On the web, `DeviceManager` starts its recovery thread anyway**, and eacp
   prints `Thread::start: this platform has no threads` on every launch. Harmless —
   the body never runs and `join` is a no-op — but it is console noise in every
   page, and the start could ask `Platform::hasThreads()` first. Not worked around.
