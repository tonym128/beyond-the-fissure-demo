// Wrap the compiled game in one HTML page that only opens with the password.
// usage: lock.mjs GAME.js GAME.wasm TEMPLATE.html OUT.html PASSWORD_FILE
//
// The game is really encrypted (AES-256-GCM, key from PBKDF2), not just hidden
// behind a prompt. Anyone holding the file can guess offline, so the password
// has to be a good one; the generated default is.
import { readFileSync, writeFileSync, existsSync, mkdirSync } from "node:fs";
import { dirname } from "node:path";
import { gzipSync } from "node:zlib";
import { randomBytes, randomInt, pbkdf2Sync, createCipheriv } from "node:crypto";

const [jsPath, wasmPath, templatePath, outPath, passwordPath] = process.argv.slice(2);
const ITERATIONS = 600000;

let password = (process.env.BTF_WEB_PASSWORD || "").trim();
if (!password && existsSync(passwordPath)) password = readFileSync(passwordPath, "utf8").trim();
if (!password) {
  const letters = "abcdefghjkmnpqrstuvwxyz23456789";
  const group = () => Array.from({ length: 4 }, () => letters[randomInt(letters.length)]).join("");
  password = [group(), group(), group()].join("-");
  mkdirSync(dirname(passwordPath), { recursive: true });
  writeFileSync(passwordPath, password + "\n", { mode: 0o600 });
}

const js = readFileSync(jsPath), wasm = readFileSync(wasmPath);
const header = Buffer.alloc(4);
header.writeUInt32LE(js.length);
const salt = randomBytes(16), iv = randomBytes(12);
const key = pbkdf2Sync(password.normalize("NFC"), salt, ITERATIONS, 32, "sha256");
const cipher = createCipheriv("aes-256-gcm", key, iv);
const sealed = Buffer.concat([
  cipher.update(gzipSync(Buffer.concat([header, js, wasm]), { level: 9 })),
  cipher.final(),
  cipher.getAuthTag(), // WebCrypto expects the tag at the end
]);

const lock = JSON.stringify({
  iterations: ITERATIONS,
  salt: salt.toString("base64"),
  iv: iv.toString("base64"),
  data: sealed.toString("base64"),
});
writeFileSync(outPath, readFileSync(templatePath, "utf8").replace("/*LOCK*/null", () => lock));
console.log(`${outPath}: ${(readFileSync(outPath).length / 1e6).toFixed(1)} MB, password: ${password}`);
