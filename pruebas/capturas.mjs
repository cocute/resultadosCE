// Descarga datos reales con worker/deportes.js y genera capturas con el programa "preview"
//   node pruebas/capturas.mjs RUTA_PREVIEW CARPETA_SALIDA
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import worker from "../worker/deportes.js";
const [preview, salida] = process.argv.slice(2);
fs.mkdirSync(salida, { recursive: true });
const tmp = fs.mkdtempSync("/tmp/datos-");
const pedir = async ruta => (await worker.fetch(new Request("http://x" + ruta))).text();
const claves = ["esp.1", "esp.2", "eng.1", "fra.1", "ita.1", "nba"];
const captura = (nombre, ...args) => {
  execFileSync(preview, ["800", "480", `${salida}/${nombre}.png`, ...args.map(String)], { stdio: "inherit" });
  console.log("captura", nombre);
};
const hoy = await pedir("/deportes?dia=0");
fs.writeFileSync(`${tmp}/hoy.txt`, hoy);
console.log(hoy);
captura("1-hoy-laliga", "lista", `${tmp}/hoy.txt`, 0);
captura("2-hoy-nba", "lista", `${tmp}/hoy.txt`, 5);
const hechos = new Set();
for (let dia = 0; dia >= -7 && hechos.size < 6; dia--) {
  const t = dia === 0 ? hoy : await pedir("/deportes?dia=" + dia);
  const f = `${tmp}/dia${-dia}.txt`;
  fs.writeFileSync(f, t);
  let liga = null;
  for (const l of t.split("\n")) {
    const c = l.split("\t");
    if (c[0] === "L") liga = c[1];
    if (c[0] === "P" && (c[2] === "post" || c[2] === "in") && !hechos.has(liga)) {
      hechos.add(liga);
      const i = claves.indexOf(liga);
      const d = await pedir(`/deportes/partido?liga=${liga}&id=${c[1]}`);
      const fd = `${tmp}/partido-${liga}.txt`;
      fs.writeFileSync(fd, d);
      console.log(`===== ${liga} ${c[1]}\n${d}`);
      captura(`3-lista-${liga}`, "lista", f, i);
      captura(`4-partido-${liga}`, "detalle", fd, i, 0, f);
      captura(`5-partido-${liga}-mas`, "detalle", fd, i, liga === "nba" ? 820 : 330, f);
      if (liga !== "nba") captura(`6-partido-${liga}-stats`, "detalle", fd, i, 1100, f);
    }
  }
}
captura("7-sin-conexion", "error");
