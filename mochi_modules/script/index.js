import { loadNative } from '../../mochinode/index.js';

export const module = 'mochiyuva';
export const entryPoint = 'mbjs_init_module';
export const runtimeExports = [
  'load', 'isLoaded', 'libuvVersion', 'status', 'defaultLoop', 'run', 'loopClose',
  'timerInit', 'timerStart', 'timerStop', 'pollInit', 'pollStart', 'pollStop',
  'asyncInit', 'asyncSend', 'close', 'strerror', 'errName', 'updateTime', 'now'
];

let native = null;
let nativeError = null;

try {
  native = await loadNative('mochiyuva.dll');
} catch (error) {
  nativeError = error;
}

function ensure() {
  if (!native) throw new Error(`mochiyuva: ${nativeError?.message || nativeError || 'native adapter unavailable'}`);
  return native;
}

export function load(path) { return ensure().load(path || undefined); }
export function isLoaded() { return native ? !!native.isLoaded() : false; }
export function libuvVersion() { return native ? Number(native.libuvVersion()) : 0; }
export function status() { return native ? String(native.status()) : JSON.stringify({ loaded: false, error: String(nativeError?.message || nativeError || '') }); }
export function defaultLoop() { return ensure().defaultLoop(); }
export function run(loop, mode) { return ensure().run(loop, mode); }
export function loopClose(loop) { return ensure().loopClose(loop); }
export function timerInit(loop) { return ensure().timerInit(loop); }
export function timerStart(timer, cbPtr, timeout, repeat) { return ensure().timerStart(timer, cbPtr, timeout, repeat); }
export function timerStop(timer) { return ensure().timerStop(timer); }
export function pollInit(loop, fd, events) { return ensure().pollInit(loop, fd, events); }
export function pollStart(poll, events, cbPtr) { return ensure().pollStart(poll, events, cbPtr); }
export function pollStop(poll) { return ensure().pollStop(poll); }
export function asyncInit(loop, cbPtr) { return ensure().asyncInit(loop, cbPtr); }
export function asyncSend(asyncHandle) { return ensure().asyncSend(asyncHandle); }
export function close(handle) { return ensure().close(handle); }
export function strerror(err) { return ensure().strerror(err); }
export function errName(err) { return ensure().errName(err); }
export function updateTime(loop) { return ensure().updateTime(loop); }
export function now(loop) { return ensure().now(loop); }

export default {
  module,
  entryPoint,
  runtimeExports,
  load,
  isLoaded,
  libuvVersion,
  status,
  defaultLoop,
  run,
  loopClose,
  timerInit,
  timerStart,
  timerStop,
  pollInit,
  pollStart,
  pollStop,
  asyncInit,
  asyncSend,
  close,
  strerror,
  errName,
  updateTime,
  now
};
