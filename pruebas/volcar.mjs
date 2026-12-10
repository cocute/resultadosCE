// Imprime lo que devuelve el Worker con datos reales de ESPN (hoy, ayer y un partido de cada liga)
import worker from "../worker/deportes.js";
const pedir = async ruta => (await worker.fetch(new Request("http://x" + ruta))).text();
for (const dia of [0, -1]) {
  const t = await pedir("/deportes?dia=" + dia);
  console.log(`===== /deportes?dia=${dia}\n` + t);
  let liga = null; const vistos = new Set();
  for (const l of t.split("\n")) {
    const c = l.split("\t");
    if (c[0] === "L") liga = c[1];
    if (c[0] === "P" && c[2] !== "pre" && !vistos.has(liga)) {
      vistos.add(liga);
      console.log(`===== partido ${liga} ${c[1]}\n` + await pedir(`/deportes/partido?liga=${liga}&id=${c[1]}`));
    }
  }
}
