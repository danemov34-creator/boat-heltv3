# UI wiring snippet (Commander)

## `data/index.html`

- Tab button: `<button … data-tab="ardu">ARDU</button>`
- Script: `<script src="/ardu_ui.js"></script>` before `app.js`

## `data/app.js`

- `renderArduTab()` → `<div id="ardu-root"></div>`
- On activate tab `ardu`: `ArgoArduUi.mount(document.getElementById("ardu-root"), toast)`
- On leave tab: `ArgoArduUi.hide()`
- Skip global 3s refresh while on ARDU (live timer inside `ardu_ui.js`)

## WebServer

Serve static: `GET /ardu_ui.js` → LittleFS `/ardu_ui.js`

## For ARGO web reuse

1. Copy `ui/ardu_ui.js` + `ui/ardu_css_fragment.css`
2. Change API host or inject:

```js
// optional: window.ArgoArduApiBase = "http://192.168.4.1";
// and patch `api()` in ardu_ui.js to prefix that base
```

3. Mount: `ArgoArduUi.mount(rootEl, toastFn)`
