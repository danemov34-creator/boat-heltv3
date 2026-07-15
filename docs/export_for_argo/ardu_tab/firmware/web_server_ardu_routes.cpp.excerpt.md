# Web routes (excerpt)

Registered in `commander/src/web_server.cpp`:

```
GET  /api/ardu/status
GET  /api/ardu/params?group=…
POST /api/ardu/params/fetch
POST /api/ardu/params/read
POST /api/ardu/params/set
POST /api/ardu/params/save
POST /api/ardu/streams/start
POST /api/ardu/radio/apply
POST /api/ardu/servo/set
GET  /ardu_ui.js
```

Static UI also: `/`, `/index.html`, `/app.js`, `/style.css` (with ARDU CSS).
