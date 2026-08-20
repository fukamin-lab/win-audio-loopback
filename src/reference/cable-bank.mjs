export const PCM_FORMAT = Object.freeze({
  samplesPerSecond: 48_000,
  bitsPerSample: 16,
  channels: 2,
  frameBytes: 4,
});

export const DEFAULT_CAPACITY_BYTES =
  (PCM_FORMAT.samplesPerSecond * PCM_FORMAT.frameBytes * 250) / 1000;

function assertAlignedByteCount(byteCount, frameBytes, label) {
  if (!Number.isSafeInteger(byteCount) || byteCount < 0 || byteCount % frameBytes !== 0) {
    throw new RangeError(`${label} must be a non-negative whole-frame byte count`);
  }
}

export class CableRing {
  constructor({ frameBytes = PCM_FORMAT.frameBytes, capacityBytes = DEFAULT_CAPACITY_BYTES } = {}) {
    assertAlignedByteCount(frameBytes, frameBytes, "frameBytes");
    assertAlignedByteCount(capacityBytes, frameBytes, "capacityBytes");
    if (frameBytes === 0 || capacityBytes === 0) {
      throw new RangeError("frameBytes and capacityBytes must be greater than zero");
    }

    this.frameBytes = frameBytes;
    this.capacityBytes = capacityBytes;
    this.storage = new Uint8Array(capacityBytes);
    this.readOffset = 0;
    this.writeOffset = 0;
    this.availableBytes = 0;
    this.generation = 1;
    this.bytesAccepted = 0;
    this.bytesReadFromCable = 0;
    this.bytesDropped = 0;
    this.protectedDropBytes = 0;
    this.silenceBytes = 0;
    this.copyProtected = false;
  }

  write(source) {
    if (!(source instanceof Uint8Array)) {
      throw new TypeError("source must be a Uint8Array");
    }
    assertAlignedByteCount(source.byteLength, this.frameBytes, "source length");
    if (this.copyProtected) {
      this.protectedDropBytes += source.byteLength;
      throw new Error("copy-protected audio cannot enter the virtual cable");
    }
    if (source.byteLength === 0) return;

    let input = source;
    if (input.byteLength >= this.capacityBytes) {
      const skippedInputBytes = input.byteLength - this.capacityBytes;
      this.bytesDropped += this.availableBytes + skippedInputBytes;
      input = input.subarray(skippedInputBytes);
      this.readOffset = 0;
      this.writeOffset = 0;
      this.availableBytes = 0;
    } else {
      const overflowBytes = Math.max(
        0,
        this.availableBytes + input.byteLength - this.capacityBytes,
      );
      if (overflowBytes > 0) {
        this.readOffset = (this.readOffset + overflowBytes) % this.capacityBytes;
        this.availableBytes -= overflowBytes;
        this.bytesDropped += overflowBytes;
      }
    }

    this.#copyIntoRing(input);
    this.availableBytes += input.byteLength;
    this.bytesAccepted += source.byteLength;
  }

  read(byteCount) {
    assertAlignedByteCount(byteCount, this.frameBytes, "read length");
    const destination = new Uint8Array(byteCount);
    if (this.copyProtected) {
      this.silenceBytes += byteCount;
      return destination;
    }
    const readableBytes = Math.min(byteCount, this.availableBytes);

    if (readableBytes > 0) {
      this.#copyOutOfRing(destination, readableBytes);
      this.availableBytes -= readableBytes;
      this.bytesReadFromCable += readableBytes;
    }

    this.silenceBytes += byteCount - readableBytes;
    return destination;
  }

  reset() {
    this.storage.fill(0);
    this.readOffset = 0;
    this.writeOffset = 0;
    this.availableBytes = 0;
    this.generation += 1;
  }

  setCopyProtected(copyProtected) {
    if (typeof copyProtected !== "boolean") {
      throw new TypeError("copyProtected must be boolean");
    }
    this.storage.fill(0);
    this.readOffset = 0;
    this.writeOffset = 0;
    this.availableBytes = 0;
    this.copyProtected = copyProtected;
    this.generation += 1;
  }

  snapshot() {
    return Object.freeze({
      capacityBytes: this.capacityBytes,
      availableBytes: this.availableBytes,
      generation: this.generation,
      bytesAccepted: this.bytesAccepted,
      bytesReadFromCable: this.bytesReadFromCable,
      bytesDropped: this.bytesDropped,
      protectedDropBytes: this.protectedDropBytes,
      silenceBytes: this.silenceBytes,
      copyProtected: this.copyProtected,
    });
  }

  #copyIntoRing(source) {
    const firstLength = Math.min(source.byteLength, this.capacityBytes - this.writeOffset);
    this.storage.set(source.subarray(0, firstLength), this.writeOffset);
    if (firstLength < source.byteLength) {
      this.storage.set(source.subarray(firstLength), 0);
    }
    this.writeOffset = (this.writeOffset + source.byteLength) % this.capacityBytes;
  }

  #copyOutOfRing(destination, byteCount) {
    const firstLength = Math.min(byteCount, this.capacityBytes - this.readOffset);
    destination.set(this.storage.subarray(this.readOffset, this.readOffset + firstLength), 0);
    if (firstLength < byteCount) {
      destination.set(this.storage.subarray(0, byteCount - firstLength), firstLength);
    }
    this.readOffset = (this.readOffset + byteCount) % this.capacityBytes;
  }
}

export class CableBank {
  constructor(options = {}) {
    this.cableA = new CableRing(options);
    this.cableB = new CableRing(options);
  }

  get(cableId) {
    if (cableId === "A") return this.cableA;
    if (cableId === "B") return this.cableB;
    throw new RangeError("cableId must be A or B");
  }
}
