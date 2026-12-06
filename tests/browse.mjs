// Loads a page in headless Chrome and prints its DOM once body has data-done, or after MS milliseconds: node tests/browse.mjs CHROME URL MS.
// Through Chrome's DevTools protocol, in real time, since a web worker does not run in the virtual time of --virtual-time-budget.
// Test code only.
import { spawn } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, existsSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const [chrome, url, ms] = process.argv.slice(2);
const profile = mkdtempSync(join(tmpdir(), "browse-"));
const proc = spawn(chrome, ["--headless=new", "--disable-gpu", "--no-first-run", "--no-default-browser-check", `--user-data-dir=${profile}`,
  "--remote-debugging-port=0", "about:blank"], { stdio: "ignore" });
const sleep = (t) => new Promise((r) => setTimeout(r, t));
let port;
for (let i = 0; i < 200 && !port; i++) {
  const f = join(profile, "DevToolsActivePort");
  if (existsSync(f)) port = readFileSync(f, "utf8").split("\n")[0];
  else await sleep(50);
}
const targets = await (await fetch(`http://127.0.0.1:${port}/json`)).json();
const ws = new WebSocket(targets.find((t) => t.type === "page").webSocketDebuggerUrl);
await new Promise((r) => ws.addEventListener("open", r));
let id = 0;
const pending = new Map();
ws.addEventListener("message", (e) => {
  const m = JSON.parse(e.data);
  if (pending.has(m.id)) { pending.get(m.id)(m.result); pending.delete(m.id); }
});
const send = (method, params = {}) => new Promise((r) => { pending.set(++id, r); ws.send(JSON.stringify({ id, method, params })); });
const value = async (expr) => (await send("Runtime.evaluate", { expression: expr, returnByValue: true }))?.result?.value;
await send("Page.navigate", { url });
const start = Date.now();
while (Date.now() - start < Number(ms)) {
  if (await value("document.body && document.body.dataset.done === '1'")) break;
  await sleep(100);
}
process.stdout.write((await value("document.documentElement.outerHTML")) || "");
ws.close();
const exited = new Promise((r) => proc.on("exit", r));
proc.kill();
await exited;
for (let i = 0; i < 20; i++) {
  try { rmSync(profile, { recursive: true, force: true }); break; } catch (e) { await sleep(100); }
}
