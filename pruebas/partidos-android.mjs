// Busca (con worker/deportes.js) días con partidos terminados para las capturas del emulador.
// Escribe líneas "nombre liga dia indice bajar" para pruebas/capturas-android.sh
import worker from "../worker/deportes.js";
const pedir = async ruta => (await worker.fetch(new Request("http://x" + ruta))).text();
const claves = ["esp.1", "esp.2", "eng.1", "fra.1", "ita.1", "nba"];
const salida = [];
const hechos = new Set();
for (let dia = 0; dia >= -7 && hechos.size < 2; dia--) {
  const t = await pedir("/deportes?dia=" + dia);
  let liga = null, n = 0;
  for (const l of t.split("\n")) {
    const c = l.split("\t");
    if (c[0] === "L") { liga = c[1]; n = 0; }
    if (c[0] !== "P") continue;
    const i = claves.indexOf(liga);
    if ((i === 0 || i === 5) && (c[2] === "post" || c[2] === "in") && !hechos.has(i)) {
      hechos.add(i);
      salida.push(`lista-${liga} ${i} ${dia} -1 0`);
      salida.push(`partido-${liga} ${i} ${dia} ${n} 0`);
      salida.push(`partido-${liga}-mas ${i} ${dia} ${n} ${i === 5 ? 700 : 300}`);
    }
    n++;
  }
}
if (!salida.length) salida.push("lista-esp.1 0 0 -1 0");
console.log(salida.join("\n"));
