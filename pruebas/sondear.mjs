// Comprueba qué formas de pedir datos a ESPN funcionan
const B = "https://site.api.espn.com/apis/site/v2/sports/";
for (const u of [
  "soccer/esp.1/scoreboard", "soccer/esp.1/scoreboard?dates=20261206", "soccer/esp.1/scoreboard?dates=20261205-20261206",
  "soccer/esp.1/scoreboard?dates=20261205-20261206&limit=300", "soccer/esp.1/scoreboard?dates=20261205-20261206&limit=100",
  "basketball/nba/scoreboard?dates=20261209", "basketball/nba/scoreboard?dates=20261208-20261209&limit=300"]) {
  try { const r = await fetch(B + u); const t = await r.text(); console.log(r.status, u, t.slice(0, 150).replace(/\s+/g, " ")); }
  catch (e) { console.log("ERR", u, e.message); }
}
