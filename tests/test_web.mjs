// index.html against a programmer that follows firmware/ble.c, pair.h, common/ota.c and the terminal of ch32fun.
//   node tests/test_web.mjs
import assert from "node:assert/strict";
import { createHash, createHmac, createPublicKey, diffieHellman, generateKeyPairSync, randomBytes } from "node:crypto";
import { readFileSync } from "node:fs";

const page = readFileSync(new URL("../index.html", import.meta.url), "utf8");
const code = page.match(/<script>([\s\S]*?)<\/script>/)[1];
const { Link, appOf, update, listen, reach, control, chipInfo } = new Function(code + "\nreturn { Link, appOf, update, listen, reach, control, chipInfo };")();

const mac = (key, ...parts) => createHmac("sha256", key).update(Buffer.concat(parts.map(p => Buffer.from(p)))).digest();

class Programmer extends EventTarget {
	constructor(key, mtu = 127) {
		super();
		Object.assign(this, { key, mtu, rx: Buffer.alloc(0), staged: Buffer.alloc(0), restarted: false, output: "", input: "", writes: 0 });
		const command = { writeValueWithoutResponse: async packet => this.write(Buffer.from(packet)) };
		this.reply = Object.assign(new EventTarget(), { startNotifications: async () => { this.trust = 0; } });
		const service = { getCharacteristic: async id => id[7] === "2" ? command : this.reply };
		this.gatt = { connect: async () => ({ getPrimaryService: async () => service }), disconnect: () => { this.gone = true; } };
	}
	write(packet) {
		assert(packet.length <= this.mtu - 3, "packet longer than the MTU");
		this.rx = Buffer.concat([this.rx, packet]);
		if (this.rx.length < 2 || this.rx.length < 2 + this.rx.readUInt16LE()) return;
		const frame = this.rx.subarray(2);
		this.rx = Buffer.alloc(0);
		if (!this.trust && frame[0] === 0xfd) {
			assert.equal(frame.length, 49);
			this.asked = (this.asked ?? 0) + 1;
			if (this.old) return this.drop();
			if (!this.open) return this.send(Buffer.from([0xfd]));
			const own = generateKeyPairSync("x25519"), raw = key => Buffer.from(key.export({ format: "jwk" }).x, "base64url");
			const publicKey = createPublicKey({ format: "jwk", key: { kty: "OKP", crv: "X25519", x: frame.subarray(1, 33).toString("base64url") } });
			const secret = diffieHellman({ privateKey: own.privateKey, publicKey }), both = Buffer.concat([frame.subarray(1, 33), raw(own.publicKey)]);
			this.session = mac(secret, "S", both);
			this.mask = mac(secret, "K", both);
			this.trust = 1;
			this.count = 0;
			return this.send(Buffer.concat([Buffer.from([0xfd]), raw(own.publicKey)]));
		}
		if (!this.trust && this.open) return this.drop();
		if (!this.trust) {
			const nonce = randomBytes(16), both = Buffer.concat([frame.subarray(1), nonce]);
			this.trust = 1;
			this.count = 0;
			if (!this.key) return this.send(Buffer.from([0xff]));
			this.session = mac(this.key, "S", both);
			return this.send(Buffer.concat([[0xff], nonce, mac(this.key, "P", both).subarray(0, 16)].map(p => Buffer.from(p))));
		}
		const count = Buffer.alloc(4), data = frame.subarray(8);
		count.writeUInt32LE(this.count++);
		assert.deepEqual(frame.subarray(0, 8), mac(this.session, "C", count, data).subarray(0, 8));
		const answer = Buffer.from(this.handle(data));
		this.send(Buffer.concat([mac(this.session, "R", count, answer).subarray(0, 8), answer]));
	}
	drop() { this.trust = 0; setTimeout(() => this.dispatchEvent(new Event("gattserverdisconnected"))); }
	send(data) {
		const size = Buffer.alloc(2);
		size.writeUInt16LE(data.length);
		const frame = Buffer.concat([size, data]);
		for (let at = 0; at < frame.length; at += this.mtu - 3) {
			const part = Uint8Array.from(frame.subarray(at, at + this.mtu - 3));
			setTimeout(() => {
				this.reply.value = new DataView(part.buffer);
				this.reply.dispatchEvent(new Event("characteristicvaluechanged"));
			});
		}
	}
	handle(c) {
		if (c.length === 1 && c[0] === 0xfd) {
			this.open = false;
			this.trust = 0;
			return Buffer.concat([Buffer.from("bench".padEnd(16, "\0")), this.key.map((byte, i) => byte ^ this.mask[i])]);
		}
		const code = c.readUInt16BE();
		if (code === 0xfef0) { this.length = c.readUInt32LE(2); this.hash = c.subarray(6, 38); return [0]; }
		if (code === 0xfef1) {
			assert(c[6] % 4 === 0 && c.length === 7 + c[6]);
			if (c.readUInt32LE(2) !== this.staged.length) return [2];
			this.staged = Buffer.concat([this.staged, c.subarray(7)]);
			return [0];
		}
		if (code === 0xfef2) {
			assert(c.length >= 7 && this.staged.length === this.length);
			if (this.damage || !createHash("sha256").update(this.staged).digest().equals(this.hash)) return [4];
			this.restarted = true;
			return [0];
		}
		if (code === 0xfefd) return [6, 0, 0, 0, 0];
		if (code === 0xfe0a) return this.debug(c);
		if (code === 0xfe0d) {
			if (this.noTarget) return [0xff];
			const text = this.output.slice(0, 200);
			this.output = this.output.slice(200);
			return [0, ...Buffer.from(text)];
		}
		if (code === 0x0608) { // the target has "hello" ready, but only every second time
			const ready = this.writes++ % 2;
			return [0, ready ? 0x89 : 0x04, ...Buffer.from("hel"), 0, ...Buffer.from("lo"), 0, 0];
		}
		if (c[0] === 0x09 && c[5] === 0x07) { this.input += c.subarray(7, 7 + c[6] - 4); return []; }
		assert.fail("unknown command " + c.toString("hex"));
	}
}

// One command of several parts for the debug module, as HandleCommandBuffer() of the firmware reads it.
Programmer.prototype.debug = function (c) {
	const answer = [];
	for (let at = 0; at < c.length;) {
		const code = c[at++];
		if (code === 0xfe) {
			const what = c[at++];
			if (what === 0x0e) answer.push(this.noTarget ? 0xc9 : 0);
			else if (what === 0x04) at += 2;
			else if (what === 0x10) { this.halted = true; answer.push(0xce, 0x10, 0x05, 0x30, 0x00, ...(this.kind ?? [0x03, 0x30])); }
			else assert.equal(what, 0x0a);
		} else if (code & 1) {
			const value = c.readUInt32LE(at);
			at += 4;
			if (code === 0x1f) { // DMCONTROL
				if (value & 2) this.resets = (this.resets ?? 0) + 1;
				if (value >>> 31) this.halted = true;
				else if (value & 0x40000000) this.halted = !!this.stuck;
			} else if (code === 0xf9 || code === 0xfb) assert.equal(value, 0x5aa50400);
			else assert(code === 0x2f && value === 0);
		} else {
			assert.equal(code, 0x20);
			answer.push(this.noTarget ? 0xff : 0, 0x82, this.halted ? 0x03 : 0x0c, 0, 0);
		}
	}
	return answer;
};

const key = randomBytes(16);
const image = Buffer.concat([randomBytes(4096 + 9001), Buffer.from("ch573-link firmware: programmer\0ch573-link firmware: dongle\0")]);
const app = appOf(new Uint8Array(image));
assert.equal(app.length % 4, 0);
assert.deepEqual(Buffer.from(app).subarray(0, image.length - 4096), image.subarray(4096));
assert.throws(() => appOf(new Uint8Array(image.subarray(0, -29))), /not ch573-link/); // 1.0 knew one role only
assert.throws(() => appOf(new Uint8Array(9000)), /not ch573-link/);
assert.throws(() => appOf(new Uint8Array(Buffer.concat([image, Buffer.alloc(55 * 4096)]))), /too big/);

for (const mtu of [23, 127]) {
	const programmer = new Programmer(key, mtu), link = new Link(programmer, key);
	await link.open();
	let progress = 0;
	await update(link, app, bytes => { progress = bytes; });
	assert(programmer.restarted && programmer.staged.equals(app) && progress === app.length);
}

const damaged = new Programmer(key), link = new Link(damaged, key);
damaged.damage = true;
await link.open();
await assert.rejects(update(link, app, () => {}), /arrived damaged/);
assert(!damaged.restarted);

await assert.rejects(new Link(new Programmer(randomBytes(16)), key).open(), /another key/);
await assert.rejects(new Link(new Programmer(null), key).open(), /no key/);

const cut = new Programmer(key), broken = new Link(cut, key);
await broken.open();
cut.handle = () => { cut.dispatchEvent(new Event("gattserverdisconnected")); return []; };
await assert.rejects(update(broken, app, () => {}), /connection .* lost/);
await broken.ended;

const talking = new Programmer(key), terminal = new Link(talking, key), typed = [...Buffer.from("ping\n")];
talking.output = "x".repeat(450) + "end";
let seen = "";
await terminal.open();
await listen(terminal, typed, () => !seen.endsWith("end"), bytes => { seen += Buffer.from(bytes); });
assert.equal(talking.input, "ping\n");
assert.equal(seen, "hello".repeat(2) + "x".repeat(450) + "end");

const alone = new Programmer(key), nobody = new Link(alone, key);
alone.noTarget = true;
await nobody.open();
await assert.rejects(listen(nobody, [], () => true, () => {}), /target does not answer/);

await assert.rejects(control(nobody, "reset"), /target does not answer/);

const board = new Programmer(key), wire = new Link(board, key);
await wire.open();
assert.equal(await control(wire, "halt"), true);
assert.match(await chipInfo(wire), /^CH32V003, ID 00300510, read protection off, halted$/);
assert(board.halted); // it stays as it was
assert.equal(await control(wire, "resume"), false);
board.kind = [0x06, 0xb0];
assert.match(await chipInfo(wire), /^CH32V006, .* protection on, running$/);
assert(!board.halted && !board.resets);
assert.equal(await control(wire, "reset"), false);
assert.equal(board.resets, 1);
board.stuck = true;
assert.equal(await control(wire, "reset"), true);
board.stuck = false;
board.kind = [0x73, 0x05];
assert.match(await chipInfo(wire), /^CH573, .*Reset it/);
board.kind = [0, 0];
await assert.rejects(chipInfo(wire), /unknown kind/);
board.kind = null;
// While the console runs: one command at a time, each with its own reply.
board.output = "y".repeat(5000);
let text = "";
const running = listen(wire, [], () => text.length < 5000, bytes => { text += Buffer.from(bytes); });
await Promise.all([control(wire, "halt"), chipInfo(wire), control(wire, "reset")]);
await running;
assert.equal(text, "y".repeat(5000));

// Without a stored key: the button is held after the second question. Then with the stored one.
const fresh = new Programmer(key), stored = new Map(), keys = { get: name => stored.get(name), set: (name, value) => stored.set(name, [...value]) };
let hints = 0;
fresh.name = "CH573 programmer";
const first = await reach(fresh, keys, () => { if (++hints === 2) fresh.open = true; });
assert(first.name === "bench" && hints === 2 && Buffer.from(stored.get("bench")).equals(key));
first.close();
fresh.name = "bench";
(await reach(fresh, keys, () => assert.fail("asked for the button again"))).close();

// The programmer got another key, and it is open already.
fresh.key = randomBytes(16);
fresh.open = true;
(await reach(fresh, keys, () => {})).close();
assert(Buffer.from(stored.get("bench")).equals(fresh.key));

const old = new Programmer(key);
old.old = true;
await assert.rejects(reach(old, keys, () => {}), /firmware 1\.2/);
assert.equal(old.asked, 3);

console.log("ok");
