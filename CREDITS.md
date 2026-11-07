# Credits

BBL JAM BOX is Blair's (blairysbeatlab): a modified version of **Felucca** by Leo Kuroshita
([@kurogedelic](https://github.com/kurogedelic), [Hügelton Instruments](https://hugelton.com)). It uses and thanks the
work below; each keeps its own licence (see [LICENSE](LICENSE), [LICENSING.md](LICENSING.md) and [LICENSES/](LICENSES/)).

- **[Felucca](https://github.com/hugelton/Felucca)** by Leo Kuroshita, Hügelton Instruments (GPL-3.0): the firmware this
  is built on (the FM-1 hardware layer, the update loader and installer, the sequencer, effects and screen code); the
  engine interface and shared DSP helpers from [Felucca-Engines](https://github.com/hugelton/Felucca-Engines)
  ([MIT](LICENSES/MIT-Felucca-Engines.txt)); the [Fukiai](https://github.com/hugelton/Fukiai) icon font
  ([MIT](LICENSES/MIT-Fukiai.txt))
- Fonts: [Inter Tight](https://github.com/rsms/inter-tight) by The Inter Project Authors, [SIL OFL 1.1](LICENSES/OFL-InterTight.txt);
  the browser emulator's labels: [DotGothic16](https://github.com/fontworks-fonts/DotGothic16) by The DotGothic16 Project Authors, [SIL OFL 1.1](LICENSES/OFL-DotGothic16.txt)
- Second core: its start, mailbox and guards from [X0X](https://github.com/charlesvestal/fm1-x0x) by [charlesvestal](https://github.com/charlesvestal)
  with the dual-core findings of [Melodee](https://github.com/keremimo/melodee) by [keremimo](https://github.com/keremimo); its audio split,
  measurements and hardening after [Jangada](https://github.com/zednaked/jangada) by [zednaked](https://github.com/zednaked) (all GPL-3.0)
- Browser emulator: after [X0X](https://github.com/charlesvestal/fm1-x0x) by [charlesvestal](https://github.com/charlesvestal) (GPL-3.0)
- Package format and boot files: [JieLi AC79 SDK](https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK) ([Apache-2.0](LICENSES/Apache-2.0.txt); three of its files are in every package, none in this tree)
- Recovery hardware: [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) by Leo Kuroshita
- Felucca's contributors, whose work is part of the code this started from: [keremimo](https://github.com/keremimo),
  [ChanceTheMaker](https://github.com/ChanceTheMaker), [andreahaku](https://github.com/andreahaku), [spinkham](https://github.com/spinkham),
  [ugai](https://github.com/ugai), [zednaked](https://github.com/zednaked), [jasonpersinger](https://github.com/jasonpersinger),
  [renebohne](https://github.com/renebohne), [gospodindilly-ops](https://github.com/gospodindilly-ops)

BBL JAM BOX's own work (Blair): the groovebox design, its screens and icons, the changes to Felucca's DIGITAL FM engine, the ANALOG
808 machines and AGE, the SAMPLER and its uploader, the master DJ filter and comb, the sound and kit saves, and the logo.

## SMK-37 port

The SMK-37 hardware layer and notes come from genkigenki (M. Geisler / makkuro), with zvenson and fc79
(github.com/genkigenki/Felucca, github.com/genkigenki/fm1-to-smk37). The flash backup uses jl-uboot-tool by
Andrey Grigoryev (kagaimiq), MIT.
