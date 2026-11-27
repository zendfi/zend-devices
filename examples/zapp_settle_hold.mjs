// A ZApp server that runs delivery boxes and pays riders when a box says the parcel arrived.
//
// The sender funds a hold in the ZApp's page:
//   zend.prize.create({ kind: "hold", price: { ngn: 3000 }, joinInSecs: 600, resolveInSecs: 86400,
//                       maxPlayers: 1, disputeSecs: 600, reference: "ORDER-118" })
// and the rider joins it. The box (python/examples/delivery_box.py) sends a `delivered` reading
// with reference ORDER-118. Zend signs it and sends it here as `device.reading`.
//
//   ZEND_APP_KEY=zapp_sk_... ZEND_WEBHOOK_SECRET=zapp_whsec_... ZEND_RESOLVER_SEED=<hex> node zapp_settle_hold.mjs
import http from "node:http";
import { ZendServer, verifyWebhook, verifyDeviceReading } from "@zendfi/appkit/server";

const zend = new ZendServer(process.env.ZEND_APP_KEY);
const ZEND_KEY = (await (await fetch("https://api.usezend.app/api/zend/v2/apps/attest/key")).json()).public_key;
const holds = new Map(); // reference → prize id; your database in real life

http.createServer(async (req, res) => {
  let raw = "";
  for await (const c of req) raw += c;
  if (!verifyWebhook(raw, req.headers["x-zend-signature"] ?? "", process.env.ZEND_WEBHOOK_SECRET)) {
    res.writeHead(401).end();
    return;
  }
  res.writeHead(200).end();
  const e = JSON.parse(raw);
  if (e.type === "prize.created" && e.data.kind === "hold") holds.set(e.data.reference, e.data.id);
  if (e.type !== "device.reading") return;

  const receipt = e.data.receipt;
  if (!verifyDeviceReading(receipt, ZEND_KEY)) return; // not signed by Zend: ignore
  const reading = JSON.parse(receipt.signed_body);   // trust only the signed copy
  if (reading.label !== "delivered" || reading.value !== 1) return;
  const prizeId = holds.get(reading.reference);
  if (!prizeId) return;

  const prize = await zend.getPrize(prizeId);
  const rider = prize.players[0];
  if (!rider || prize.status !== "open") return;
  // The sender can still stop this during the wait (10 minutes here), in case the box was tampered with.
  await zend.resolvePrize(prizeId, [rider.address], [prize.pot_usd], process.env.ZEND_RESOLVER_SEED);
  console.log(`Paid the rider for ${reading.reference} (reading ${reading.id})`);
}).listen(8080);
