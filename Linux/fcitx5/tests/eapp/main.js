// Electron test window: loads the test page named by IMN (and IMAC=1 for the autocompleting address bar).
const { app, BrowserWindow } = require('electron');
app.whenReady().then(() => { const w = new BrowserWindow({ width: 700, height: 260 }); w.loadURL('http://127.0.0.1:8765/?n=' + (process.env.IMN || 'electron') + (process.env.IMAC === '1' ? '&ac=1' : '')); });
