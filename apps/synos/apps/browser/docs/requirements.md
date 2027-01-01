# Browser — requirements (as-built tier)

- **DR-WEB-1** (R-WEB-1, 2) `model/Engine.*` steers Chromium (`--headless=new`) over the DevTools protocol; `model/Pipe.*` is the process, its two
  pipes (descriptors 3 and 4, no port) and two threads. It ends with the app (`PR_SET_PDEATHSIG`) and its own output goes nowhere.
  `Engine::find`: `SYNOS_BROWSER_ENGINE`, else the user's own under `$XDG_DATA_HOME/synos/browser/engine`, else the system's.
- **DR-WEB-2** (R-WEB-2) `synos-browser-engine install|status|remove`: apt with lists of its own fetches `chromium` and `chromium-common` from Debian's security
  archive and checks the signature; `current` points at the one in use. The menu's *Renew the web engine* and the button of an empty
  browser run it. Nothing renews it by itself.
- **DR-WEB-3** (R-WEB-3) `addressOf` (`model/Address.cpp`) makes an `http(s)` address or a search; every other scheme is words. An address without a scheme is
  tried with https, then http when nobody answers. A certificate that is wrong is said and cannot be passed over.
- **DR-WEB-4** (R-WEB-1, 9, 10) One tab at a time sends pictures (`Page.startScreencast`, JPEG 85), none behind the screen. The reading thread decodes; the app
  takes the newest. At most 1440 pixels across (`pixels=` in `$XDG_CONFIG_HOME/synos/browser.conf`).
- **DR-WEB-5** (R-WEB-4) `App::finger` goes to the engine as it is, two fingers too;
  each touch carries the finger's own time, or a busy processor would take the speed out of a scroll; Chromium makes the scrolling and its running on. A finger that rests 500 ms
  becomes a right button, which the script answers for links.
- **DR-WEB-6** (R-WEB-5, 7) `model/PageScript.h` runs in a world of its own beside every page and frame: the field with the focus (only within 1.5 s of a touch), lists,
  held links, the title, full screen. `PageView` is the SDK's text field and holds no text. The page gets its new height 120 ms after the keyboard rests.
- **DR-WEB-7** (R-WEB-6, 8) `model/Places.*`: `places` and `tabs` in `$XDG_DATA_HOME/synos/browser`, mode 0600, 400 places. Words go to DuckDuckGo (`search=`, an address up to the
  words). Tabs of the last time sleep until they are shown. *Clear* stops the engine and deletes its profile.
- **DR-WEB-8** Downloads go to `~/Downloads`. `app launch synos.browser page=<address>` opens a page.
- **DR-WEB-9** Suites `synos_browser_model`, and `synos_browser_live`: the real shell, app and engine on pages of the test's own server, skipped without an engine.
  `SYNOS_BROWSER_TRACE` names a file that gets what is on the screen, for the test only.
