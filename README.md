# Mossfot

A generative ambient garden for the M-VAVE FM-1. By JRNDM. GPL-3.0-only.

> **Do not install this yet.** It has only run in the simulator, never on a real FM-1.

| Control | What it does |
| --- | --- |
| SELECT | Choose a spot |
| ALGORITHM | Choose a plant |
| PRESETS | Skip to the next time of day |
| HOME | Plant. Hold: remove |
| ARP | Water |
| SEQ | Sing |
| PLAY | Beat: off, slow, jungle. With jungle, a drum kit grows out of the ground and Mossfot plays it |
| REC | Rain |
| FX SEL ENV LFO EDIT GLO | Stutter, scratch, resonate, wash, gate, drift. Tap to latch, hold to play |
| KNOB 1-4 | Filter, rate, snare decay, space |
| SAVE + KNOB 1-4 | Bass tone, glide, voice pitch, drum drive |
| SAVE | Save the garden |
| Keys, OCT- OCT+ | Bass. Lit keys are in the current scale |

Built on [fm1-base](https://github.com/tidelands/fm1-base) (MPL-2.0).
Drums: [Virtuosity Drums](https://github.com/sfzinstruments/virtuosity_drums) by Versilian Studios (CC0).

    git clone --recursive https://github.com/JRandommusic/mossfot
    ./build.sh --host && tests/run_tests.sh    # simulator
    ./build.sh --web                           # browser
    ./build.sh                                 # FM-1 package (JieLi toolchain)
