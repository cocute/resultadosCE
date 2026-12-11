// Worker de Cloudflare para la app "Resultados CE" (Windows CE del coche).
//   GET /deportes?dia=0                    -> partidos del día (0 hoy, -1 ayer, 1 mañana...)
//   GET /deportes/partido?liga=esp.1&id=N  -> detalle de un partido (goles, tarjetas, estadísticas...)
// Se despliega solo desde GitHub (wrangler.jsonc). No necesita secretos.

export default {
  async fetch(req) {
    const path = new URL(req.url).pathname.replace(/\/+$/, "");
    if (path.startsWith("/deportes")) return deportes(req, path);
    return new Response("Resultados CE: usa /deportes o /deportes/partido?liga=esp.1&id=...\n", { headers: { "Content-Type": "text/plain; charset=utf-8" } });
  },
};


const LIGAS = [
  ["esp.1", "LaLiga", "soccer"], ["esp.2", "Segunda", "soccer"], ["eng.1", "Premier", "soccer"],
  ["fra.1", "Ligue 1", "soccer"], ["ita.1", "Serie A", "soccer"], ["nba", "NBA", "basketball"],
];
const ESPN = "https://site.api.espn.com/apis/site/v2/sports/";
const TZ = "Europe/Madrid";

const limpia = v => String(v ?? "").replace(/[\t\r\n]+/g, " ").trim();
const linea = (...c) => c.map(limpia).join("\t");

async function espn(url) {
  const r = await fetch(url, { cf: { cacheTtl: 20, cacheEverything: true } });
  if (!r.ok) throw new Error("ESPN respondió " + r.status);
  return r.json();
}

// Fecha AAAAMMDD en hora de Madrid
function ymd(d) {
  const p = {};
  for (const x of new Intl.DateTimeFormat("en-GB", { timeZone: TZ, year: "numeric", month: "2-digit", day: "2-digit" }).formatToParts(d)) p[x.type] = x.value;
  return p.year + p.month + p.day;
}
const hora = d => new Intl.DateTimeFormat("es-ES", { timeZone: TZ, hour: "2-digit", minute: "2-digit", hour12: false }).format(d);
const fechaUTC = s => new Date(Date.UTC(+s.slice(0, 4), +s.slice(4, 6) - 1, +s.slice(6, 8), 12));
const sumaDias = (s, n) => new Date(fechaUTC(s).getTime() + n * 864e5).toISOString().slice(0, 10).replace(/-/g, "");

// Texto corto del estado: "21:00", "67'", "Descanso", "3º C 5:12", "Final"...
function estado(status, fecha, deporte, competidores) {
  const t = (status && status.type) || {};
  const nombre = (t.name || "") + " " + (t.shortDetail || "") + " " + (t.detail || "");
  if (/POSTPONED/i.test(nombre)) return ["x", "Aplazado"];
  if (/CANCEL/i.test(nombre)) return ["x", "Cancelado"];
  if (/SUSPEND|ABANDON/i.test(nombre)) return ["x", "Suspendido"];
  if (t.state === "pre") return ["pre", fecha ? hora(new Date(fecha)) : ""];
  if (t.state === "post") {
    const pen = (competidores || []).filter(c => c.shootoutScore != null);
    if (pen.length === 2) return ["post", `Final (pen. ${pen[0].shootoutScore}-${pen[1].shootoutScore})`];
    if (/PEN/i.test(nombre)) return ["post", "Final (pen.)"];
    if (/AET|OT|OVERTIME|EXTRA/i.test(t.name + " " + t.shortDetail)) return ["post", "Final (prór.)"];
    return ["post", "Final"];
  }
  if (/HALF/i.test(nombre)) return ["in", "Descanso"];
  if (deporte === "basketball") {
    const p = status.period || 0;
    if (/END/i.test(nombre)) return ["in", p > 4 ? "Fin prórroga" : `Fin ${p}º C`];
    return ["in", (p > 4 ? "Prór." : `${p}º C`) + " " + (status.displayClock || "")];
  }
  return ["in", status.displayClock || t.shortDetail || "En juego"];
}

const ordenar = cs => {
  const casa = cs.find(c => c.homeAway === "home") || cs[0] || {};
  const fuera = cs.find(c => c.homeAway === "away") || cs[1] || {};
  return [casa, fuera];
};
const colorEquipo = c => /^[0-9a-f]{6}$/i.test((c.team || {}).color || "") ? c.team.color : "";
const nombreEquipo = c => (c.team && (c.team.shortDisplayName || c.team.displayName || c.team.name)) || "?";
const tanteo = c => (c.score && typeof c.score === "object" ? c.score.displayValue : c.score) ?? "";

async function deportes(req, path) {
  const h = { "Content-Type": "text/plain; charset=utf-8", "Cache-Control": "no-store", "Access-Control-Allow-Origin": "*" };
  const q = new URL(req.url).searchParams;
  try {
    const txt = path === "/deportes/partido" ? await partido(q.get("liga"), q.get("id")) : await jornada(+q.get("dia") || 0);
    return new Response(txt, { headers: h });
  } catch (e) {
    return new Response(linea("X", "Error: " + e.message) + "\n", { status: 502, headers: h });
  }
}

async function jornada(dia) {
  dia = Math.max(-60, Math.min(60, Math.round(dia)));
  const objetivo = ymd(new Date(Date.now() + dia * 864e5));
  // ESPN usa fechas de EE. UU.: pedimos también el día anterior y nos quedamos con los partidos del día en hora de Madrid
  const largo = new Intl.DateTimeFormat("es-ES", { timeZone: "UTC", weekday: "long", day: "numeric", month: "long" }).format(fechaUTC(objetivo));
  const corto = dia === 0 ? "Hoy" : dia === -1 ? "Ayer" : dia === 1 ? "Mañana"
    : new Intl.DateTimeFormat("es-ES", { timeZone: "UTC", weekday: "short", day: "numeric" }).format(fechaUTC(objetivo));
  const out = [linea("D", largo.charAt(0).toUpperCase() + largo.slice(1), corto, dia, hora(new Date()))];
  // (ESPN no admite rangos de fechas: dos peticiones por liga)
  const res = await Promise.all(LIGAS.map(async ([liga, , dep]) => {
    try {
      const dos = await Promise.all([sumaDias(objetivo, -1), objetivo].map(f => espn(`${ESPN}${dep}/${liga}/scoreboard?dates=${f}`)));
      const vistos = new Set(), events = [];
      for (const r of dos) for (const ev of r.events || []) if (!vistos.has(ev.id)) { vistos.add(ev.id); events.push(ev); }
      return { events };
    } catch (e) { return { error: e.message + (e.cause ? " (" + (e.cause.code || e.cause.message) + ")" : "") }; }
  }));
  LIGAS.forEach(([liga, nombre, dep], i) => {
    const r = res[i];
    out.push(linea("L", liga, nombre, r.error ? "error" : "", r.error || ""));
    if (r.error) return;
    const evs = (r.events || []).filter(ev => ymd(new Date(ev.date)) === objetivo).sort((a, b) => new Date(a.date) - new Date(b.date));
    for (const ev of evs) {
      const comp = (ev.competitions || [])[0] || {};
      const [casa, fuera] = ordenar(comp.competitors || []);
      const [st, det] = estado(ev.status || comp.status, ev.date, dep, [casa, fuera]);
      out.push(linea("P", ev.id, st, det, nombreEquipo(casa), nombreEquipo(fuera),
        st === "pre" ? "" : tanteo(casa), st === "pre" ? "" : tanteo(fuera), colorEquipo(casa), colorEquipo(fuera)));
    }
  });
  return out.join("\n") + "\n";
}

async function partido(liga, id) {
  const def = LIGAS.find(l => l[0] === liga);
  if (!def || !/^\d+$/.test(id || "")) throw new Error("Partido no válido");
  const dep = def[2];
  const s = await espn(`${ESPN}${dep}/${liga}/summary?event=${id}`);
  const comp = ((s.header || {}).competitions || [])[0] || {};
  const [casa, fuera] = ordenar(comp.competitors || []);
  const idCasa = String(casa.id || (casa.team || {}).id || "");
  const [st, det] = estado(comp.status, comp.date, dep, [casa, fuera]);
  const gi = s.gameInfo || {};
  const fecha = comp.date ? new Intl.DateTimeFormat("es-ES", { timeZone: TZ, weekday: "short", day: "numeric", month: "short", hour: "2-digit", minute: "2-digit" }).format(new Date(comp.date)) : "";
  const estadio = (gi.venue && gi.venue.fullName) || "";
  const publico = gi.attendance ? Number(gi.attendance).toLocaleString("es-ES") : "";
  const arbitro = (gi.officials || [])[0];
  const arb = arbitro && dep === "soccer" ? (arbitro.displayName || arbitro.fullName || "") : "";
  // H local visitante golesL golesV estado detalle fecha estadio publico arbitro colorL colorV
  const out = [linea("H", nombreEquipo(casa), nombreEquipo(fuera), st === "pre" ? "" : tanteo(casa), st === "pre" ? "" : tanteo(fuera), st, det,
    fecha, estadio, publico, arb, colorEquipo(casa), colorEquipo(fuera))];
  const lado = teamId => teamId == null ? "-" : String(teamId) === idCasa ? "L" : "V";
  if (dep === "soccer") await futbol(s, liga, id, comp, st, lado, idCasa, out);
  else baloncesto(s, casa, fuera, st, idCasa, out);
  return out.join("\n") + "\n";
}

/* --------- Fútbol --------- */
async function futbol(s, liga, id, comp, st, lado, idCasa, out) {
  let evs = [];
  for (const k of s.keyEvents || []) {
    const tipo = ((k.type && (k.type.type + " " + k.type.text)) || "").toLowerCase();
    const jug = (k.participants || []).map(p => (p.athlete || {}).displayName).filter(Boolean);
    let ic = null;
    if (/miss|saved/.test(tipo) && /penal/.test(tipo)) ic = "M";
    else if (k.scoringPlay || /goal|penalty---scored|penalty - scored/.test(tipo)) ic = /own/.test(tipo) ? "O" : /penal/.test(tipo) ? "P" : "G";
    else if (/red/.test(tipo)) ic = "R";
    else if (/yellow/.test(tipo)) ic = "A";
    else if (/substitution/.test(tipo)) ic = "C";
    if (!ic) continue;
    let texto = jug[0] || "";
    if (ic === "C") {
      const m = /([^.]+?) replaces ([^.]+?)(?:\.|$)/.exec(k.text || "");
      texto = m ? `Entra ${m[1].trim()}, sale ${m[2].trim()}` : jug.length > 1 ? `Entra ${jug[0]}, sale ${jug[1]}` : texto;
    } else if (ic !== "A" && ic !== "R" && jug[1]) texto += ` (asist. ${jug[1]})`;
    evs.push({ ic, min: (k.clock || {}).displayValue || "", lado: lado((k.team || {}).id), texto });
  }
  if (!evs.length && st !== "pre") {
    // Respaldo: los "details" del marcador traen goles y tarjetas
    try {
      const fecha = comp.date ? new Date(comp.date).toISOString().slice(0, 10).replace(/-/g, "") : "";
      const sb = await espn(`${ESPN}soccer/${liga}/scoreboard?dates=${fecha}`);
      const ev = (sb.events || []).find(e => String(e.id) === String(id));
      for (const d of ((ev && ev.competitions[0].details) || [])) {
        const ic = d.scoringPlay ? (d.ownGoal ? "O" : d.penaltyKick ? "P" : "G") : d.redCard ? "R" : d.yellowCard ? "A" : null;
        if (!ic) continue;
        evs.push({ ic, min: (d.clock || {}).displayValue || "", lado: lado((d.team || {}).id), texto: (d.athletesInvolved || []).map(a => a.displayName).join(", ") });
      }
    } catch (e) { /* sin detalles */ }
  }
  const sec = (titulo, iconos, vacio, icono) => {
    const l = evs.filter(e => iconos.includes(e.ic));
    if (!l.length && !vacio) return;
    out.push(linea("S", titulo, icono));
    if (!l.length) out.push(linea("X", vacio));
    for (const e of l) out.push(linea("E", e.lado, e.ic, e.min, e.texto + (e.ic === "O" ? " (p.p.)" : e.ic === "P" ? " (pen.)" : e.ic === "M" ? " (penalti fallado)" : "")));
  };
  if (st === "pre") out.push(linea("X", "El partido aún no ha empezado."));
  else {
    sec("Goles", "GOPM", "Sin goles", "gol");
    sec("Tarjetas", "AR", "Sin tarjetas", "tarjeta");
    sec("Cambios", "C", null, "cambio");
  }

  // Estadísticas
  const NOMBRES = [["possessionPct", "Posesión", "%"], ["totalShots", "Tiros"], ["shotsOnTarget", "Tiros a puerta"],
    ["wonCorners", "Córners"], ["foulsCommitted", "Faltas"], ["offsides", "Fueras de juego"],
    ["yellowCards", "Amarillas"], ["redCards", "Rojas"], ["saves", "Paradas"], ["accuratePasses", "Pases buenos"]];
  const eq = (s.boxscore || {}).teams || [];
  const ec = eq.find(t => String((t.team || {}).id) === idCasa) || eq[0];
  const ef = eq.find(t => t !== ec);
  if (ec && ef && (ec.statistics || []).length) {
    const val = (t, n) => { const x = (t.statistics || []).find(z => z.name === n); return x ? x.displayValue : null; };
    const filas = NOMBRES.map(([n, et, suf]) => [val(ec, n), et, val(ef, n), suf]).filter(f => f[0] != null && f[2] != null);
    if (filas.length && st !== "pre") {
      out.push(linea("S", "Estadísticas", "stats"));
      for (const [a, et, b, suf] of filas) out.push(linea("K", a + (suf || ""), et, b + (suf || "")));
    }
  }

  // Alineaciones
  for (const r of s.rosters || []) {
    const lista = r.roster || [];
    if (!lista.length) continue;
    const ladoR = r.homeAway ? (r.homeAway === "home" ? "L" : "V") : String((r.team || {}).id) === idCasa ? "L" : "V";
    out.push(linea("S", "Alineación " + ((r.team || {}).shortDisplayName || (r.team || {}).displayName || ""), "camiseta", ladoR));
    // J dorsal nombre posición sustituido(1/0)
    const fila = j => linea("J", j.jersey || "", (j.athlete || {}).displayName || "", (j.position || {}).abbreviation || "", j.subbedOut ? "1" : "");
    for (const j of lista.filter(j => j.starter)) out.push(fila(j));
    const sup = lista.filter(j => !j.starter && j.subbedIn);
    if (sup.length) { out.push(linea("B", "Entraron", "")); for (const j of sup) out.push(fila(j)); }
  }
}

/* --------- Baloncesto --------- */
function baloncesto(s, casa, fuera, st, idCasa, out) {
  if (st === "pre") { out.push(linea("X", "El partido aún no ha empezado.")); return; }
  // Parciales por cuarto
  const lc = c => (c.linescores || []).map(l => l.displayValue ?? l.value ?? "");
  const pc = lc(casa), pf = lc(fuera), n = Math.max(pc.length, pf.length);
  if (n) {
    out.push(linea("S", "Parciales", "reloj"));
    const cab = ["Equipo"];
    for (let i = 0; i < n; i++) cab.push(i < 4 ? `${i + 1}º` : `P${i - 3}`);
    out.push(linea("T", ...cab, "Total"));
    out.push(linea("F", nombreEquipo(casa), ...Array.from({ length: n }, (_, i) => pc[i] ?? ""), tanteo(casa)));
    out.push(linea("F", nombreEquipo(fuera), ...Array.from({ length: n }, (_, i) => pf[i] ?? ""), tanteo(fuera)));
  }
  // Estadísticas de equipo
  const NOMBRES = [["fieldGoalPct", "% tiros de campo"], ["threePointFieldGoalPct", "% triples"], ["freeThrowPct", "% tiros libres"],
    ["totalRebounds", "Rebotes"], ["assists", "Asistencias"], ["steals", "Robos"], ["blocks", "Tapones"],
    ["turnovers", "Pérdidas"], ["pointsInPaint", "Puntos en la zona"], ["fastBreakPoints", "Contraataque"], ["largestLead", "Máxima ventaja"]];
  const eq = (s.boxscore || {}).teams || [];
  const ec = eq.find(t => String((t.team || {}).id) === idCasa) || eq[0];
  const ef = eq.find(t => t !== ec);
  if (ec && ef) {
    const val = (t, n) => { const x = (t.statistics || []).find(z => z.name === n); return x ? x.displayValue : null; };
    const pct = (v, n) => v != null && /Pct$/.test(n) && !/%/.test(v) ? v + "%" : v;
    const filas = NOMBRES.map(([n, et]) => [pct(val(ec, n), n), et, pct(val(ef, n), n)]).filter(f => f[0] != null && f[2] != null);
    if (filas.length) { out.push(linea("S", "Estadísticas", "stats")); for (const f of filas) out.push(linea("K", ...f)); }
  }
  // Jugadores
  const COLS = [["MIN", "MIN"], ["PTS", "PTS"], ["REB", "REB"], ["AST", "AST"], ["FG", "TC"], ["3PT", "3P"], ["FT", "TL"], ["STL", "ROB"], ["BLK", "TAP"], ["TO", "PÉR"], ["+/-", "+/-"]];
  const jugadores = (s.boxscore || {}).players || [];
  jugadores.sort((a, b) => (String((a.team || {}).id) === idCasa ? 0 : 1) - (String((b.team || {}).id) === idCasa ? 0 : 1));
  for (const p of jugadores) {
    const est = (p.statistics || [])[0];
    if (!est) continue;
    const et = (est.labels || est.names || []).map(x => String(x).toUpperCase());
    const cols = COLS.filter(([k]) => et.includes(k));
    out.push(linea("S", (p.team || {}).shortDisplayName || (p.team || {}).displayName || "Jugadores", "balon", String((p.team || {}).id) === idCasa ? "L" : "V"));
    out.push(linea("T", "Jugador", ...cols.map(c => c[1])));
    const atl = est.athletes || [];
    const fila = (tipo, nombre, stats) => out.push(linea(tipo, nombre, ...cols.map(([k]) => (stats || [])[et.indexOf(k)] ?? "")));
    const nom = a => (a.athlete || {}).shortName || (a.athlete || {}).displayName || "";
    for (const a of atl.filter(a => a.starter && !a.didNotPlay)) fila("F", nom(a), a.stats);
    const banco = atl.filter(a => !a.starter && !a.didNotPlay && (a.stats || []).length);
    if (banco.length) { out.push(linea("B", "Banquillo", ...cols.map(() => ""))); for (const a of banco) fila("F", nom(a), a.stats); }
    if ((est.totals || []).length) fila("B", "Total", est.totals);
  }
}
