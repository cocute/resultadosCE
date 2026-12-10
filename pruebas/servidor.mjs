// Servidor local que ejecuta worker/deportes.js en Node (para probar la app sin desplegar el Worker).
//   node pruebas/servidor.mjs [puerto]
import http from "node:http";
import worker from "../worker/deportes.js";
const puerto = +process.argv[2] || 8787;
http.createServer(async (req, res) => {
  try {
    const r = await worker.fetch(new Request("http://localhost" + req.url));
    res.writeHead(r.status, Object.fromEntries(r.headers));
    res.end(Buffer.from(await r.arrayBuffer()));
  } catch (e) { res.writeHead(500); res.end(String(e)); }
}).listen(puerto, () => console.log("Escuchando en http://localhost:" + puerto));
