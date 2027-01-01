# Browser — requirements (intent tier)

The founder, 2027-01-01: *"synos need browser too"*. Normative: *shall / must / may not*. Ids are stable. As built:
[`docs/requirements.md`](docs/requirements.md).

- **R-WEB-1** A web browser for a finger, as an app of synos: pages, back, forward, reload, an address, tabs. The shell does not become a display
  server for it (R-SCOPE-2): the engine has no window, and the app shows its pictures.
- **R-WEB-2** The engine is **Chromium**, a program of its own and not part of the package. It is the newest one there is for the user; one that
  is missing is said, with the way to get it. It can be got and renewed **without root**, and only from a source whose signature is checked.
- **R-WEB-3** The engine keeps its sandbox. Nobody but the app can steer it: no port is opened. The app opens web addresses only, no file and no script.
- **R-WEB-4** A finger on the page is the page's: it scrolls and runs on (R-SDK-7), two fingers zoom, a long press on a link offers a new tab.
- **R-WEB-5** A text field of a page brings up the synos keyboard, with the layer and enter key that suit it; what is typed is in no log and no
  event. A field that the page chose by itself does not raise the keyboard. The field typed in stays in sight.
- **R-WEB-6** One field takes an address or words to search for, and offers places seen before while one types.
- **R-WEB-7** What an engine without a window cannot show, the app shows: a list to choose from, a page's questions, a page that fails, a download.
- **R-WEB-8** It goes on where it was: the tabs of the last time are there, and load when they are looked at. Favourites and history are on
  this machine only, readable by the user only, and can be cleared with everything that sites have stored.
- **R-WEB-9** The screen never waits for the engine. An engine or a page that ends is said, with a way to go on.
- **R-WEB-10** Behind the screen it draws nothing. Video is decoded in software (the Rockchip decoder takes the board down).
- **R-WEB-11** *(open)* Sending a file to a site, copy and paste, passwords kept, a site that asks for a name and password in a dialog of the
  browser, camera and microphone for a page: not built.
