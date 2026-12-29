// What the page has to know before it loads an instrument, asked to the modules themselves: describe_wasm.mjs OUT NAME...
import { readFileSync, writeFileSync } from "node:fs";
import { open } from "../web/strings-wasm.js";

const [out, ...names] = process.argv.slice(2);
let all;
const instruments = names.map((id) => {
  const x = open(readFileSync(new URL(`../web/wasm/${id}.wasm`, import.meta.url)));
  all ??= x.settings();
  return { id, ...x.describe() };
});
const lines = (list) => `[\n  ${list.map((x) => JSON.stringify(x)).join(",\n  ")}]`;
writeFileSync(out, `{"settings": ${lines(all.settings)},\n"halls": ${JSON.stringify(all.halls)},\n"arrays": ${JSON.stringify(all.arrays)},\n"instruments": ${lines(instruments)}}\n`);
