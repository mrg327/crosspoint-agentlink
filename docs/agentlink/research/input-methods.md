# Text input on e-ink: what ships, what the research says, what fits

Research for the AgentLink keyboard on the X4 Pro (480 x 800 portrait, SSD1677, GT911 touch, no
haptics, no speaker, no microphone, a frontlight), December 2026. The keyboard as built is in
[MVP.md](../MVP.md) ("Panel updates", "Swipe typing"): taps and swipes go to the PC, which decodes
them and types into the agent's terminal; nothing on the panel changes while a finger is down, and
one fast refresh about 0.5 s after the last touch shows the text and four candidates.

**The short answer.** The panel cannot answer a tap in time, and the shipping devices that try pay
in ghosting or in hardware this reader lacks. The owner's choice (no per-tap flash, a decoder that
forgives) is what the research supports. The gains left are in typing less: canned replies, the
PC's microphone, and a decoder that knows the session's words.

## Shipping devices

| Device | Text input | Feedback and refresh |
| --- | --- | --- |
| Kindle (Paperwhite, basic) | On-screen QWERTY with word suggestions above the keys ([user guide][kug]). No swipe typing, no voice | Not documented. In use: the keyboard area updates fast with no flash, and a full flash is left to page turns |
| Kindle Scribe | The same keyboard, plus handwriting with a pen. Handwriting becomes text on export, converted in the cloud and reviewed on the device ([Amazon][scribe]) | Not documented |
| Kobo (Elipsa, Sage with a pen) | On-screen keyboard; handwriting to text in "advanced notebooks", by MyScript's engine ([MyScript][kobo]) | Not documented |
| PocketBook | On-screen keyboard. Not verified here beyond that | Not verified |
| Boox (Android) | Its own keyboard has three tabs: keys, handwriting recognition word by word, and speech to text from the built-in microphone; Bluetooth keyboards; any Android keyboard from the store, so Gboard or SwiftKey swipe typing works ([Boox][boox]) | Per-app refresh modes: Speed, A2 and X trade grey levels and ghosting for speed; newer models have a second display controller for it ([myereader][myer]). Reviewers report swipe trails left on the panel and missed first strokes with phone keyboards |
| reMarkable | Typed text in notebooks from an on-screen keyboard or the Type Folio hardware keyboard; handwriting converted to text on request ([reMarkable][rm]) | Not documented |
| Supernote | On-screen keyboard in several languages, a handwriting keyboard, and notes with real-time recognition that work offline after the first use ([Supernote keyboard][snkb], [recognition][snhw]) | Not documented |

The makers document their input methods and not how a key press is drawn; the next section has
what is known of that. What they share:

- **Nobody ships gesture typing of their own on e-ink.** It appears only where Android brings a
  phone keyboard, and there the moving trail is the problem: it has to be drawn in a fast 1-bit
  mode and it ghosts.
- **Handwriting is the e-ink-native input**, because pens get a dedicated low-latency path, and
  recognition is MyScript or a cloud service. It needs a pen digitizer.
- **Voice exists only on Boox**, which has a microphone and Android's recognizers.
- **Suggestions are common** (Kindle's strip): a word picked is several keys, and so several
  refreshes, not made.

### How tap feedback is drawn

E Ink controllers offer several waveforms; the names are E Ink's, the times vary by panel:

| Waveform | Time | Greys | Ghosting | Used for |
| --- | --- | --- | --- | --- |
| GC16 (full) | 450-700 ms, flashes | 16 | Clears it | Page turns, clean-up |
| DU | 120-300 ms, no flash | To black or white only | Some | Menus, key highlights, text entry |
| A2 | about 120 ms (20-30 ms on Onyx's pen path) | Black and white only | Builds up; needs a GC to clear | Pens, scrolling, "speed" modes |
| REGAL / GL16 | 300-450 ms | 16 | Low, no flash | Text pages |

Figures: [NXP][nxp], [epdiy][epdiy], [Onyx SDK notes][onyx]. A tapped key is shown by inverting the
key or popping a label in a small window with DU or A2, then restoring it: two partial updates per
key, each leaving a little residue that the next full refresh removes. On controllers that run
regions in parallel (the i.MX EPDC, Onyx's second controller) the next key can start before the
last finishes. Perceived latency is the waveform time plus the pipeline, so 150-300 ms on a good
device; phones answer in tens of milliseconds, and people notice touch feedback later than roughly
30-85 ms as late ([Kaaresoja et al. 2014][kaar]).

### This panel

The SSD1677 here runs one update at a time and is busy until it ends: about 0.5 s for a fast
refresh and 1.8 s for a full one (the driver's notes; the bare panel is sold at 0.42 s partial,
1.5 s fast, 3.5 s full, [vendor listing][gd426]). There is no A2-class waveform in use and no
parallel regions. A flash per tap would therefore cap typing near two keys a second, hold back the
next update, and ghost. Windowed updates exist in the SDK (`FreeInkDisplay::displayWindow`,
experimental, not exposed by `HalDisplay`), and the driver has an opt-in fast-DU shortcut
(`FREEINK_X4PRO_FAST_DU_SHORTCUT`, about 80 ms saved per refresh). Neither brings a tap flash
under the 100 ms that would make it feel attached to the finger.

## Research

- **Gesture keyboards.** SHARK2 ([Kristensson and Zhai 2004][shark2]) matches the finger's path
  against each word's ideal path through the key centres on two channels, shape and location, and
  weighs the result with a language model; [Zhai and Kristensson 2012][wgk] review a decade of it.
  It is what the daemon does now. In the field, gesture typing was somewhat faster than tapping and
  preferred ([Reyal et al. 2015][reyal]). Its feedback is the trail and the word; the word alone,
  shown at the end, is enough to work with, which is what this panel can give.
- **Tap decoding with a language model.** Treating each tap as evidence, not a key, and combining
  it with a language model roughly halves errors ([Goodman et al. 2002][goodman]). A touch model
  with a per-key spread beats nearest-key selection ([Bi and Zhai 2013][bayes]). Decoding the whole
  sentence at once, with no correction along the way, is fast and accurate ([Vertanen et al.
  2015][velo]), and a language model takes a noisy keyboard's word error rate from tens of percent
  to a few ([Fowler et al. 2015][fowler]). On a watch-sized keyboard decoding makes both tapping
  and gestures usable ([Gordon et al. 2016][watch]).
- **Typing without seeing the keys react.** With a decoder, people type on a keyboard that is not
  drawn at all at speeds near their normal ones after practice ([Zhu et al. 2018][invis]). This is
  the strongest support for no per-tap flash: the decoder, not the eye, absorbs the imprecision.
- **Suggestions cost attention.** In a study of 37,000 people, autocorrection went with faster
  typing and using word predictions with slower typing ([Palin et al. 2019][palin]). Reading a
  strip takes longer than the keys it saves unless the word is long ([Quinn and Zhai 2016][quinn]).
  On e-ink the balance moves: a strip is only visible after a pause and a refresh, but each key
  saved is also a tap that cannot be seen.
- **Feedback without the screen.** Tactile feedback improves speed and accuracy on touch keyboards
  ([Hoggan et al. 2008][hoggan]); sound does much of the same. This reader has neither, which
  leaves light.
- **Speech.** Dictation was about three times faster than a phone keyboard, with fewer errors
  after correction ([Ruan et al. 2018][ruan]).

## Fit to this device

What exists: tap and swipe decoding on the PC, four candidates, a symbols layer, hold to send. On
synthetic strokes the layout scores 87.5 % top-1 and 99.2 % top-4 for common words, so about one
word in eight needs a candidate tap, and each of those is a pause, a refresh and a tap: about a
second and a half. Options, ranked by value for effort:

| # | Option | Value | Effort | Notes |
| --- | --- | --- | --- | --- |
| 1 | **Quick replies.** A grid of large tiles above or in place of the keys: yes, no, continue, stop, run the tests, commit, explain, plus the session's recent prompts and the agent's slash commands. One tap fills the line; hold Send as now | High. Most replies to an agent are a few stock phrases; a tile is one touch, no decoding, one refresh | Low. The reader draws tiles from a list the daemon sends; the PC already types text. Glyph tiles with a word under them, per the glyph rule | The list belongs to the daemon's config, so it can differ by agent |
| 2 | **Voice from the PC's microphone.** A mic key: hold to talk, release to stop. The PC records, transcribes locally and types the text; the reader shows it at the pause like any other words | High at a desk: about three times typing speed, and the reader stays a remote control | Low on the reader (one key, three states: idle, listening, working), medium on the PC (capture, a local recognizer, the same `kb` path) | No microphone on the reader. Local recognition keeps speech on the PC. Not for shared rooms |
| 3 | **A decoder that knows the session.** Add the words on screen to the lexicon with a boost: file names, identifiers, branch names and commands from the agent's last message and the repo. Rescore candidates with the previous words (a bigram or small neural model), for taps and swipes | High. Raises top-1, and every point of top-1 saves a 1.5 s correction. Developer words are the ones no dictionary has | PC only. No firmware change, no new refreshes | Measure with `agentlink-keys eval` before and after |
| 4 | **Completion in the strip.** After two or three taps, offer the long words that start so, session words first | Medium for long words and identifiers, low for common ones (the research above) | Low: the strip exists; the daemon fills it | Show it only when a candidate is at least four letters longer than what was typed, to save the pause |
| 5 | **A frontlight tick.** Pulse the frontlight for 30-50 ms on key-down as the tap's acknowledgement | Medium: the only feedback this hardware can give inside 100 ms. No ghosting, no refresh | Low: `HalFrontlight` exists. A setting, off by default | Needs a trial: it may read as a flicker. Power is negligible |
| 6 | **Landscape keyboard.** 800 px wide: a key pitch of about 80 px against 48, two thumbs | Medium for taps; swipes already decode well, and the text box shrinks to a few lines | Medium: a second layout, rotation of the keyboard screen, the decoder's layout | Run the synthetic eval on the landscape layout first; build only if top-1 gains several points |
| 7 | **A trail or key flash in a window** (`displayWindow`) | Low to medium: confirms a swipe was seen | Medium, with risk: an experimental path, 0.4-0.5 s busy per update, ghosting | Against the no-flash choice. If tried: draw the finished trail once, after lift, with the pause's refresh |
| 8 | **Split keyboard** | Low: gains come with a new layout to learn ([Oulasvirta et al. 2013][kalq]) | Medium | Skip |
| 9 | **Handwriting** | Low: a finger on a 4.3-inch capacitive panel, no pen | High | Skip |

**Order.** 1, then 3 (no firmware), then 2. Try 5 in an afternoon. Decide 6 by the eval. Leave 7.

**Measures to keep.** Characters sent per refresh and per minute, top-1 and top-4 from the eval,
and the share of words that needed a candidate tap, from the daemon's own log of a real session.

## Sources

Fetched for this document:

- [Kindle Paperwhite user guide][kug], Amazon: word suggestions above the keyboard.
- [Kindle Scribe handwriting conversion][scribe], Amazon.
- [Kobo and MyScript][kobo], MyScript.
- [4 tips to maximize your input speed on BOOX][boox], Onyx: keys, handwriting, speech, Bluetooth and store keyboards.
- [The case for better E Ink optimisation][myer]: Boox refresh modes and typing latency, by observation.
- [Convert handwritten notes into text][rm], reMarkable.
- [Keyboard][snkb] and [Handwriting recognition][snhw], Supernote.
- [EPD rendering][onyx], unofficial Onyx SDK notes: A2, DU, GC times.
- [GDEQ0426T82 listing][gd426]: refresh times of an 800 x 480 SSD1677 panel.

Waveform times from search summaries of [NXP's note][nxp] and [epdiy's update modes][epdiy], not
read in full.

Papers, cited from the literature and not re-read for this document; check a figure against the
paper before building on it:

- [Kristensson and Zhai 2004][shark2], SHARK2: a large vocabulary shorthand writing system for pen-based computers, UIST.
- [Zhai and Kristensson 2012][wgk], The word-gesture keyboard: reimagining keyboard interaction, CACM.
- [Reyal, Zhai and Kristensson 2015][reyal], Performance and user experience of touchscreen and gesture keyboards in a lab setting and in the wild, CHI.
- [Goodman, Venolia, Steury and Parker 2002][goodman], Language modeling for soft keyboards, IUI.
- [Bi and Zhai 2013][bayes], Bayesian touch: a statistical criterion of target selection with finger touch, UIST.
- [Vertanen et al. 2015][velo], VelociTap: investigating fast mobile text entry using sentence-based decoding of touchscreen keyboard input, CHI.
- [Fowler et al. 2015][fowler], Effects of language modeling and its personalization on touchscreen typing performance, CHI.
- [Gordon, Ouyang and Zhai 2016][watch], WatchWriter: tap and gesture typing on a smartwatch miniature keyboard with statistical decoding, CHI.
- [Zhu, Luo, Terry, Gajos, Zhai 2018][invis], Typing on an invisible keyboard, CHI.
- [Palin et al. 2019][palin], How do people type on mobile devices? Observations from a study with 37,000 volunteers, MobileHCI.
- [Quinn and Zhai 2016][quinn], A cost-benefit study of text entry suggestion interaction, CHI.
- [Hoggan, Brewster and Johnston 2008][hoggan], Investigating the effectiveness of tactile feedback for mobile touchscreens, CHI.
- [Kaaresoja, Brewster and Lantz 2014][kaar], Towards the temporally perfect virtual button, ACM TAP.
- [Ruan et al. 2018][ruan], Comparing speech and keyboard text entry for short messages in two languages on touchscreen phones, IMWUT.
- [Oulasvirta et al. 2013][kalq], Improving two-thumb text entry on touchscreen devices (KALQ), CHI.

[kug]: https://d1ergij2b6wmg5.cloudfront.net/kug/kindle_all_new_paperwhite_v2/v1/en-US/html/kug.html
[scribe]: https://www.aboutamazon.com/news/devices/kindle-scribe-update-new-features
[kobo]: https://www.myscript.com/blog/kobo-and-myscript
[boox]: https://shop.boox.com/blogs/news/maximize-your-input-speed
[myer]: https://myereader.substack.com/p/the-case-for-better-e-ink-optimisation
[rm]: https://support.remarkable.com/articles/Knowledge/Convert-handwritten-notes-into-text
[snkb]: https://support.supernote.com/keyboard
[snhw]: https://support.supernote.com/handwriting-recognition
[onyx]: https://progressive-kiwi.github.io/onyx-inking-unofficial-docs/epd-rendering.html
[nxp]: https://community.nxp.com/t5/i-MX-Processors-Knowledge-Base/Dithering-Implementation-for-Eink-Display-Panel/ta-p/1100219
[epdiy]: https://deepwiki.com/vroland/epdiy/5.3-update-modes
[gd426]: https://buyepaper.com/products/gdeq0426t82-t01c
[shark2]: https://doi.org/10.1145/1029632.1029640
[wgk]: https://doi.org/10.1145/2330667.2330689
[reyal]: https://doi.org/10.1145/2702123.2702597
[goodman]: https://doi.org/10.1145/502716.502753
[bayes]: https://doi.org/10.1145/2501988.2502058
[velo]: https://doi.org/10.1145/2702123.2702135
[fowler]: https://doi.org/10.1145/2702123.2702503
[watch]: https://doi.org/10.1145/2858036.2858242
[invis]: https://doi.org/10.1145/3173574.3174013
[palin]: https://doi.org/10.1145/3338286.3340120
[quinn]: https://doi.org/10.1145/2858036.2858305
[hoggan]: https://doi.org/10.1145/1357054.1357300
[kaar]: https://doi.org/10.1145/2611387
[ruan]: https://doi.org/10.1145/3161187
[kalq]: https://doi.org/10.1145/2470654.2481383
