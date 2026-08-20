import assert from "node:assert/strict";
import test from "node:test";

import { CableBank, CableRing, DEFAULT_CAPACITY_BYTES, PCM_FORMAT } from "../src/reference/cable-bank.mjs";

function bytes(...values) {
  return Uint8Array.from(values);
}

test("V1 format and 250 ms capacity are fixed", () => {
  assert.deepEqual(PCM_FORMAT, {
    samplesPerSecond: 48_000,
    bitsPerSample: 16,
    channels: 2,
    frameBytes: 4,
  });
  assert.equal(DEFAULT_CAPACITY_BYTES, 48_000);
});

test("one cable returns exactly the whole frames written", () => {
  const cable = new CableRing({ capacityBytes: 16 });
  cable.write(bytes(0, 1, 2, 3, 4, 5, 6, 7));
  assert.deepEqual(cable.read(8), bytes(0, 1, 2, 3, 4, 5, 6, 7));
  assert.equal(cable.snapshot().availableBytes, 0);
});

test("underrun is zero-filled and counted", () => {
  const cable = new CableRing({ capacityBytes: 16 });
  cable.write(bytes(1, 2, 3, 4));
  assert.deepEqual(cable.read(8), bytes(1, 2, 3, 4, 0, 0, 0, 0));
  assert.equal(cable.snapshot().silenceBytes, 4);
});

test("overflow drops the oldest complete frame", () => {
  const cable = new CableRing({ capacityBytes: 16 });
  cable.write(bytes(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11));
  cable.write(bytes(12, 13, 14, 15, 16, 17, 18, 19));
  assert.deepEqual(
    cable.read(16),
    bytes(4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19),
  );
  assert.equal(cable.snapshot().bytesDropped, 4);
});

test("an oversized write keeps only its newest frames", () => {
  const cable = new CableRing({ capacityBytes: 16 });
  cable.write(bytes(0, 1, 2, 3));
  cable.write(bytes(4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23));
  assert.deepEqual(
    cable.read(16),
    bytes(8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23),
  );
  assert.equal(cable.snapshot().bytesDropped, 8);
});

test("reset clears buffered audio and advances generation", () => {
  const cable = new CableRing({ capacityBytes: 16 });
  cable.write(bytes(1, 2, 3, 4));
  const before = cable.snapshot();
  cable.reset();
  assert.deepEqual(cable.read(4), bytes(0, 0, 0, 0));
  assert.equal(cable.snapshot().generation, before.generation + 1);
});

test("Cable A and Cable B have independent audio and counters", () => {
  const bank = new CableBank({ capacityBytes: 16 });
  assert.notEqual(bank.get("A"), bank.get("B"));

  bank.get("A").write(bytes(1, 1, 1, 1));
  bank.get("B").write(bytes(2, 2, 2, 2));

  assert.deepEqual(bank.get("A").read(4), bytes(1, 1, 1, 1));
  assert.deepEqual(bank.get("B").read(4), bytes(2, 2, 2, 2));
  bank.get("A").reset();
  assert.equal(bank.get("A").snapshot().generation, 2);
  assert.equal(bank.get("B").snapshot().generation, 1);
});

test("copy protection clears buffered audio, rejects writes, and returns silence", () => {
  const cable = new CableRing({ capacityBytes: 16 });
  cable.write(bytes(1, 2, 3, 4));
  cable.setCopyProtected(true);
  assert.throws(
    () => cable.write(bytes(5, 6, 7, 8)),
    /copy-protected audio cannot enter/,
  );
  assert.deepEqual(cable.read(4), bytes(0, 0, 0, 0));
  assert.equal(cable.snapshot().availableBytes, 0);
  assert.equal(cable.snapshot().copyProtected, true);
  assert.equal(cable.snapshot().protectedDropBytes, 4);

  cable.setCopyProtected(false);
  cable.write(bytes(9, 10, 11, 12));
  assert.deepEqual(cable.read(4), bytes(9, 10, 11, 12));
});

test("misaligned input and invalid cable IDs fail closed", () => {
  const bank = new CableBank({ capacityBytes: 16 });
  assert.throws(() => bank.get("A").write(bytes(1, 2)), /whole-frame/);
  assert.throws(() => bank.get("A").read(2), /whole-frame/);
  assert.throws(() => bank.get("C"), /A or B/);
});
