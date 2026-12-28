// Copyright (c) Meta Platforms, Inc. and affiliates.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.


// No serial console, logs, network requests or persistent handles. Read in
// bounded blocks, then compare a second device read with the reopened file.
// The backup goes into a file it creates in the chosen folder, never one that
// is there: a save-file picker truncates an existing file it is given before
// the page sees it, so an earlier backup picked there would be lost.
const BLOCK = 8192;
const PACKET = 1024;
// The loader's readLoop owns the Web Serial reader. Consume only the buffered
// SLIP bytes; do not open a second reader or trace the flash contents.
export async function receiveFrame(transport, expected, timeout=12000) {
  const result = new Uint8Array(expected);
  let count = 0, started = false, escape = false;
  const deadline = performance.now() + timeout;
  for (;;) {
    if (performance.now() >= deadline) throw Error("RX-TIMEOUT-" + count);
    const buf = transport.buffer;
    if (!(buf instanceof Uint8Array)) throw Error("RX-TRANSPORT");
    if (!buf.length) {
      await new Promise(resolve => setTimeout(resolve, 1));
      continue;
    }
    transport.buffer = new Uint8Array(0);
    for (let i = 0; i < buf.length; i++) {
      let b = buf[i];
      if (!started) {
        if (b !== 0xc0) throw Error("RX-HEADER");
        started = true;
        continue;
      }
      if (escape) {
        escape = false;
        if (b === 0xdc) b = 0xc0;
        else if (b === 0xdd) b = 0xdb;
        else throw Error("RX-ESCAPE-" + count);
      } else if (b === 0xdb) {
        escape = true;
        continue;
      } else if (b === 0xc0) {
        if (count !== expected) throw Error("RX-SHORT-" + count);
        transport.buffer = buf.slice(i + 1);
        return result;
      }
      if (count >= expected) throw Error("RX-LONG");
      result[count++] = b;
    }
  }
}

function words(...values) {
  const bytes = new Uint8Array(4 * values.length);
  const view = new DataView(bytes.buffer);
  values.forEach((v, i) => view.setUint32(4 * i, v, true));
  return bytes;
}

// Use the bundled esptool transport. Only one data packet may be in flight.
// Never put device data or exception strings in the status or the log.
async function readBlock(loader, offset, phase) {
  const bytes = new Uint8Array(BLOCK);
  const transport = loader.transport;
  if (loader.ESP_READ_FLASH !== 0xd2) throw Error("Unsupported reader");
  phase("COMMAND");
  const result = await loader.checkCommand("read flash", 0xd2, words(offset, BLOCK, PACKET, 1));
  if (result !== 0) throw Error("Read command failed");
  for (let pos = 0; pos < BLOCK; pos += PACKET) {
    phase("DATA-" + (pos / PACKET + 1));
    const frame = await receiveFrame(transport, PACKET);
    if (!(frame instanceof Uint8Array) || frame.length !== PACKET) throw Error("Incomplete read");
    bytes.set(frame, pos);
    phase("ACK");
    await transport.write(words(pos + PACKET));

  }
  phase("TRAILER");
  const trailer = await receiveFrame(transport, 16);
  if (!(trailer instanceof Uint8Array) || trailer.length !== 16) throw Error("Incomplete read");
  return bytes;
}
// "<stem>.bin", else "<stem>-2.bin" and so on: a name nothing in `folder` has.
async function newFile(folder, stem) {
  for (let n = 1; n <= 100; n++) {
    const name = n === 1 ? `${stem}.bin` : `${stem}-${n}.bin`;
    try {
      await folder.getFileHandle(name);
    } catch (error) {
      if (error?.name !== "NotFoundError") throw error;
      return folder.getFileHandle(name, { create: true });
    }
  }
  throw Error("No free file name");
}

// Resolves to the backup file's name.
export async function saveBackup(loader, size, folder, stem, check, progress, stage = () => {}) {
  stage("STUB");
  if (!loader.IS_STUB || ![1, 2, 4, 8, 16, 32].includes(size / 1048576)) throw Error("Unsupported flash");
  check();
  let first;
  for (const pass of [1, 2]) {
    check();
    const phase = label => stage("PROBE-" + pass + "-" + label);
    const sample = await readBlock(loader, 0, phase);
    if (pass === 1) first = sample;
    else {
      phase("COMPARE");
      if (!first.every((byte,i) => byte === sample[i])) throw Error("Probe differs");
    }
  }
  check();
  stage("CREATE");
  const handle = await newFile(folder, stem);
  check();
  if ((await handle.getFile()).size !== 0) throw Error("File exists");
  stage("OPEN");
  const output = await handle.createWritable({ mode: "exclusive" });
  try {
    for (let offset = 0; offset < size; offset += BLOCK) {
      check();
      const data = await readBlock(loader, offset, label => stage("READ-" + label));
      check();
      stage("SAVE");
      await output.write(data);
      progress((offset + BLOCK) / (2 * size));
    }
    check();
    if ((await handle.getFile()).size !== 0) throw Error("File changed");
    stage("CLOSE");
    await output.close();
  } catch (error) {
    await output.abort().catch(() => {});
    throw error;
  }
  stage("REOPEN");
  const saved = await handle.getFile();
  if (saved.size !== size) throw Error("Wrong backup length");
  for (let offset = 0; offset < size; offset += BLOCK) {
    check();
    stage("FILE");
    const file = new Uint8Array(await saved.slice(offset, offset + BLOCK).arrayBuffer());
    const device = await readBlock(loader, offset, label => stage("REREAD-" + label));
    check();
    stage("COMPARE");
    if (file.length !== BLOCK || !device.every((byte, i) => byte === file[i])) throw Error("Backup differs");
    progress((size + offset + BLOCK) / (2 * size));
  }
  check();
  return handle.name;
}
