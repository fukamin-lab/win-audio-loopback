import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";

test("kernel transport owns two distinct CableRing members", async () => {
  const header = await readFile(
    new URL("../driver/transport/VirtualCableTransport.h", import.meta.url),
    "utf8",
  );
  assert.match(header, /CableRing m_cableA;/);
  assert.match(header, /CableRing m_cableB;/);
  assert.doesNotMatch(header, /static\s+CableRing/);
  assert.match(header, /kCapacityBytes/);
  assert.match(header, /KSPIN_LOCK m_lock/);
  assert.match(header, /SetCopyProtected/);
  assert.match(header, /CableRing\* Get/);
  assert.match(header, /shared\/CableRingCore\.h/);
  assert.match(header, /core::CableRingCore m_core/);
});

test("kernel transport is generic and contains no Meeting Copilot coupling", async () => {
  const files = [
    new URL("../driver/transport/VirtualCableTransport.h", import.meta.url),
    new URL("../driver/transport/VirtualCableTransport.cpp", import.meta.url),
  ];
  for (const file of files) {
    const source = await readFile(file, "utf8");
    assert.doesNotMatch(source, /Meeting\s*Copilot/i);
    assert.doesNotMatch(source, /Zoom|ChatGPT/i);
    assert.doesNotMatch(source, /ExAllocatePoolWithTag\s*\(/);
  }
});

test("kernel wrapper and native test share the portable C++ core", async () => {
  const core = await readFile(
    new URL("../shared/CableRingCore.h", import.meta.url),
    "utf8",
  );
  const nativeTest = await readFile(
    new URL("./native/cable_ring_core_test.cpp", import.meta.url),
    "utf8",
  );
  assert.match(core, /class CableRingCore final/);
  assert.match(core, /ProtectedDropBytes/);
  assert.doesNotMatch(core, /ntddk|windows\.h|std::vector|std::mutex/i);
  assert.match(nativeTest, /shared\/CableRingCore\.h/);
  assert.match(nativeTest, /CableRingCore cableA/);
  assert.match(nativeTest, /CableRingCore cableB/);
});
